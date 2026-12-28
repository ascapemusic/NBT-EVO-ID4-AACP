/* nbt_carplay: the end of the car's VIN, for the name the iPhone shows: "MINI 12345", the brand and the VIN's last
 * five characters, as the car's own Bluetooth name and factory CarPlay (car_name() in cp_airplay.c).
 * Asked of the head unit's own diagnostic server, as nbt_reset does (HSFZ on 127.0.0.1 port 6801; car 2026-11-24/25:
 * the head unit, 0x63, answers there for itself): UDS ReadDataByIdentifier 22 F1 90, the VIN (17 characters). Once it
 * has answered, the answer is kept for the rest of the boot in RAM (VIN5_RAM) and in the package folder (VIN5_FILE),
 * which stands in when the server does not answer (e.g. while a tester works on the car), so the name stays the same.
 * Only the five characters are kept, and the log does not show them (car_name() logs the name without them). A slow
 * failure (a server that takes the connection but does not answer) is noted in RAM (VIN5_TRIED), and for 5 minutes
 * later sessions do not ask again, so it costs at most one start 2 s.
 * The car's brand from the same answer: the VIN's first three characters, the
 * maker's code (WMI), WMW / WMZ MINI, SCA Rolls-Royce, any other BMW (every NBT is in one of the three). Kept as a word
 * in BRAND_FILE ("bmw", "mini", "rr"; no VIN characters), which native_service, nbt_carplay and the iDrive menu read while
 * the Car brand setting is Automatic (no car.brand, the default). car_vin_boot() reads it at every head-unit start
 * (boot.sh, nbt_carplay --read-vin), so Android Auto has it too without CarPlay ever starting.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "cp.h"

#define TESTER 0xF4      /* the diagnostic tester's address, as nbt_reset */
#define HEAD_UNIT 0x63
#define VIN5_RAM "/fs/ram3/nbt-aa-native/car.vin5"
#define VIN5_FILE "/var/opt/hmi/data/rw/NbtAndroidAutoRT/car.vin5"
#define VIN5_TRIED "/fs/ram3/nbt-aa-native/car.vin5.tried"   /* ms_now() of the last slow failure */
#define RETRY_MS (5 * 60 * 1000)
#define BRAND_FILE "/var/opt/hmi/data/rw/NbtAndroidAutoRT/car.brand.vin"

static const char* const BRAND_WORD[3] = {"bmw", "mini", "rr"};
static const char* const BRAND_LABEL[3] = {"BMW", "MINI", "Rolls-Royce"};

/* the maker from the VIN's first three characters: 0 BMW, 1 MINI, 2 Rolls-Royce */
static int wmi_brand(const unsigned char* v)
{
    if (!memcmp(v, "SCA", 3))
        return 2;
    if (!memcmp(v, "WMW", 3) || !memcmp(v, "WMZ", 3))
        return 1;
    return 0;
}

static int wait_fd(int fd, int out, int ms)
{
    fd_set set;
    struct timeval tv;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    return select(fd + 1, out ? 0 : &set, out ? &set : 0, 0, &tv);
}

static int read_all(int s, unsigned char* b, unsigned n, long long until)
{
    unsigned got = 0;
    while (got < n) {
        const long long left = until - ms_now();
        int r;
        if (left <= 0 || wait_fd(s, 0, (int)left) <= 0)
            return -1;
        r = (int)read(s, b + got, n - got);
        if (r <= 0)
            return -1;
        got += (unsigned)r;
    }
    return 0;
}

/* n characters of 0-9 / A-Z without I, O and Q, as a VIN has */
static int vin_chars(const unsigned char* v, int n)
{
    int i;
    for (i = 0; i < n; ++i)
        if (!((v[i] >= '0' && v[i] <= '9') || (v[i] >= 'A' && v[i] <= 'Z')) || v[i] == 'I' || v[i] == 'O' ||
            v[i] == 'Q')
            return 0;
    return 1;
}

/* a real VIN, not an empty unit's placeholder (all one character, e.g. 00000000000000000) */
static int vin_ok(const unsigned char* v)
{
    int i, same = 1;
    for (i = 1; i < 17; ++i)
        if (v[i] != v[0])
            same = 0;
    return vin_chars(v, 17) && !same;
}

/* 0 = the VIN's last five characters in out and its maker in *brand; otherwise why not (for the log). 2 s at most. */
static const char* ask(char out[6], int* brand)
{
    static const unsigned char req[11] = {0, 0, 0, 5, 0x00, 0x01, TESTER, HEAD_UNIT, 0x22, 0xF1, 0x90};
    static char why[48];
    const long long until = ms_now() + 2000;
    struct sockaddr_in a;
    unsigned char hdr[6], body[256];
    int s, flags, err = 0, tries, resent = 0;
    socklen_t elen = sizeof(err);
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(6801);
    a.sin_addr.s_addr = inet_addr("127.0.0.1");
    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0)
        return "no socket";
    if (s >= FD_SETSIZE) {   /* select() could not watch it */
        close(s);
        return "socket number too high";
    }
    flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
    if ((connect(s, (struct sockaddr*)&a, sizeof(a)) < 0 && errno != EINPROGRESS) || wait_fd(s, 1, 1000) <= 0 ||
        getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &elen) < 0 || err) {
        close(s);
        return "port 6801 does not answer";
    }
    fcntl(s, F_SETFL, flags);
    snprintf(why, sizeof(why), "no answer");
    if (write(s, req, sizeof(req)) != (int)sizeof(req))
        snprintf(why, sizeof(why), "request not sent");
    else
        for (tries = 0; tries < 8; ++tries) {
            unsigned len, ctrl;
            if (read_all(s, hdr, 6, until))
                break;
            len = ((unsigned)hdr[0] << 24) | ((unsigned)hdr[1] << 16) | ((unsigned)hdr[2] << 8) | hdr[3];
            ctrl = ((unsigned)hdr[4] << 8) | hdr[5];
            if (len > sizeof(body) || read_all(s, body, len, until)) {
                snprintf(why, sizeof(why), "answer not read");
                break;
            }
            if (ctrl == 0x0002)   /* the acknowledgement of our request */
                continue;
            if (ctrl != 0x0001) {   /* 0x0040 and up: HSFZ refused it (e.g. 0x0043, no such unit) */
                snprintf(why, sizeof(why), "HSFZ answer %04x", ctrl);
                break;
            }
            if (len < 5 || body[0] != HEAD_UNIT || body[1] != TESTER)   /* not ours */
                continue;
            if (body[2] == 0x7F && body[3] != 0x22)   /* a refusal of some other request */
                continue;
            if (body[2] == 0x7F && body[4] == 0x78)   /* responsePending */
                continue;
            if (body[2] == 0x7F && body[4] == 0x21 && resent < 2 && until - ms_now() > 400) {   /* busy, e.g. at start */
                usleep(150 * 1000);
                if (write(s, req, sizeof(req)) != (int)sizeof(req)) {
                    snprintf(why, sizeof(why), "request not sent");
                    break;
                }
                ++resent;
                continue;
            }
            if (body[2] == 0x7F) {
                snprintf(why, sizeof(why), "refused, 7F 22 %02X", body[4]);
                break;
            }
            if (len >= 2 + 3 + 17 && body[2] == 0x62 && body[3] == 0xF1 && body[4] == 0x90 && vin_ok(body + 5)) {
                memcpy(out, body + 5 + 12, 5);
                out[5] = 0;
                *brand = wmi_brand(body + 5);
                close(s);
                return 0;
            }
            snprintf(why, sizeof(why), "no VIN in the answer (%u bytes)", len);
            break;
        }
    close(s);
    return why;
}

/* 5 characters from a file we wrote */
static int kept(const char* path, char out[6])
{
    char t[8];
    if (file_read(path, t, sizeof(t)) != 5 || !vin_chars((const unsigned char*)t, 5))
        return -1;
    memcpy(out, t, 5);
    out[5] = 0;
    return 0;
}

/* 1 = a slow failure less than RETRY_MS ago in this boot */
static int failed_lately(void)
{
    char t[24];
    const int n = file_read(VIN5_TRIED, t, sizeof(t) - 1);
    if (n <= 0)
        return 0;
    t[n] = 0;
    return ms_now() - strtoll(t, 0, 10) < RETRY_MS;
}

int car_vin_brand(void)
{
    char t[8];
    const int n = file_read(BRAND_FILE, t, sizeof(t) - 1);
    int b;
    if (n <= 0)
        return -1;
    t[n] = 0;
    t[strcspn(t, "\r\n")] = 0;
    for (b = 0; b < 3; ++b)
        if (!strcmp(t, BRAND_WORD[b]))
            return b;
    return -1;
}

/* an answer: the five characters in RAM (this boot) and in the package folder, the maker in BRAND_FILE (each written
 * there only when it changes) */
static void keep_answer(const char vin5[6], int brand)
{
    char before[6];
    file_write(VIN5_RAM, vin5, 5);
    if (kept(VIN5_FILE, before) || strcmp(before, vin5))
        file_write(VIN5_FILE, vin5, 5);
    if (car_vin_brand() != brand)
        file_write(BRAND_FILE, BRAND_WORD[brand], (unsigned)strlen(BRAND_WORD[brand]));
    say("vin: from the head unit's diagnostic server, made by %s", BRAND_LABEL[brand]);
}

int car_vin5(char out[6])
{
    const char* why = 0;
    int brand = 0;
    if (!kept(VIN5_RAM, out))   /* this boot's answer */
        return 0;
    if (failed_lately())
        why = "no answer a few minutes ago, not asked again yet";
    else {
        const long long t0 = ms_now();
        why = ask(out, &brand);
        if (!why) {
            keep_answer(out, brand);
            return 0;
        }
        if (ms_now() - t0 >= 500) {   /* slow: spare the next sessions the wait */
            char t[24];
            snprintf(t, sizeof(t), "%lld", ms_now());
            file_write(VIN5_TRIED, t, (unsigned)strlen(t));
        }
    }
    if (!kept(VIN5_FILE, out)) {
        say("vin: the head unit's diagnostic server did not give it (%s); the one kept in %s", why, VIN5_FILE);
        return 0;
    }
    say("vin: none, the name is the brand alone (the head unit's diagnostic server: %s)", why);
    return -1;
}

int car_vin_boot(void)
{
    char vin5[6];
    const char* why = 0;
    const long long t0 = ms_now();
    int brand = 0, tries = 0;
    while (kept(VIN5_RAM, vin5)) {   /* until this boot's answer is there (a CarPlay session may get it first) */
        why = ask(vin5, &brand);
        ++tries;
        if (!why) {
            keep_answer(vin5, brand);
            if (tries > 1)
                say("vin: answered at the %d. try, %lld s after this program's start", tries, (ms_now() - t0) / 1000);
            return 0;
        }
        if (tries == 1)
            say("vin: no answer yet (%s), asking again every 5 s for 3 minutes", why);
        if (ms_now() - t0 > 180 * 1000) {
            say("vin: no answer in 3 minutes (%s); the name and the brand stay as kept from earlier", why);
            return 1;
        }
        sleep_ms(5000);
    }
    say("vin: already read in this boot");
    return 0;
}
