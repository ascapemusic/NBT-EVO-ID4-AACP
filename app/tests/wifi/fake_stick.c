/* PC test (tests/test_wifi_air.py): a USB Wi-Fi stick and the phone at the other end of the air, for the real nbt_wifi.c. The
 * stick is one that rtw88 would drive (0bda:b812), without a chip: rtw88_nbt_tx() hands the frame to the phone, rtw88_nbt_rx()
 * what the phone sent. The phone joins with its own side of WPA2 (message 2 and 4, CCMP) and is a network interface of this PC
 * (a tap): what the kernel sends there goes through the air to the car.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * FAKE_AIR: a folder. The files there switch things: plugged (the stick is in the USB port), phone (it is near, and joins),
 * deaf (nothing of the car reaches the phone). FAKE_TAP: the interface, made by the test.
 */
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <linux/if_tun.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "rtw88/rtw88_nbt.h"
/* the phone's own copy: ccmp_*() keep the key's state for one caller at a time, which here is nbt_wifi.c */
#define wpa_pmk phone_pmk
#define wpa_prf phone_prf
#define wpa_ptk phone_ptk
#define wpa_mic phone_mic
#define wpa_wrap phone_wrap
#define wpa_unwrap phone_unwrap
#define ccmp_encrypt phone_encrypt
#define ccmp_decrypt phone_decrypt
#define ieee80211_hdrlen phone_hdrlen
#include "wifi_crypto.c"
#include "wifi_usb.h"

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

static const unsigned char CAR[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55}, PHONE[6] = {0x5a, 0xaa, 0xbb, 0xcc, 0xdd, 0xee};
static const char* g_air;
static int g_tap = -1, g_open;

static int is(const char* what)
{
    char p[200];
    snprintf(p, sizeof(p), "%s/%s", g_air ? g_air : ".", what);
    return !access(p, F_OK);
}

/* ---- wifi_usb.h ---- */

int wusb_start(void)
{
    struct ifreq r;
    g_air = getenv("FAKE_AIR");
    memset(&r, 0, sizeof(r));
    snprintf(r.ifr_name, IFNAMSIZ, "%s", getenv("FAKE_TAP"));
    r.ifr_flags = IFF_TAP | IFF_NO_PI;
    g_tap = open("/dev/net/tun", O_RDWR | O_NONBLOCK);
    return g_tap < 0 || ioctl(g_tap, TUNSETIFF, &r) ? -1 : 0;
}
void wusb_stop(void) { close(g_tap); }
const struct wusb_id* wusb_present(void)
{
    static struct wusb_id id = {0x0bda, 0xb812, "RTL8812BU", 1};
    return is("plugged") ? &id : 0;
}
struct wusb* wusb_open(void) { g_open = 1; return (struct wusb*)&g_open; }
int wusb_gone(const struct wusb* u) { (void)u; return !is("plugged"); }
int wusb_wedged(const struct wusb* u) { (void)u; return 0; }
void wusb_stopping(void) { }
unsigned wusb_nout(const struct wusb* u) { (void)u; return 3; }
int wusb_reg(struct wusb* u, int in, unsigned a, void* b, unsigned n) { (void)u; (void)in; (void)a; (void)b; (void)n; return ENXIO; }
int wusb_out(struct wusb* u, unsigned i, const void* b, unsigned n, unsigned ms) { (void)u; (void)i; (void)b; (void)n; (void)ms; return ENXIO; }
int wusb_in(struct wusb* u, void* b, unsigned n, unsigned ms) { (void)u; (void)b; (void)n; (void)ms; return -1; }
int wusb_eject(void) { return -1; }
int wusb_close(struct wusb* u) { (void)u; g_open = 0; return 0; }
void wusb_spin_us(unsigned us) { usleep(us); }

/* ---- the air: frames to the car wait here for rtw88_nbt_rx() ---- */

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_c = PTHREAD_COND_INITIALIZER;
static struct { unsigned n; unsigned char f[1700]; } g_q[512];
static unsigned g_q_at, g_q_n;

static void to_car(const unsigned char* f, unsigned n)
{
    pthread_mutex_lock(&g_m);
    if (g_q_n < 512) {
        const unsigned i = (g_q_at + g_q_n++) % 512;
        memcpy(g_q[i].f, f, n);
        g_q[i].n = n;
        pthread_cond_signal(&g_c);
    }
    pthread_mutex_unlock(&g_m);
}

/* ---- the phone ---- */

static enum { AWAY, SCAN, AUTH, ASSOC, WPA, ON } g_state;
static unsigned char g_rsn[22], g_ssid[32], g_pmk[32], g_ptk[48], g_snonce[32];
static unsigned g_ssid_n;
static unsigned long long g_pn;
static pthread_mutex_t g_cm = PTHREAD_MUTEX_INITIALIZER;   /* the key's state */

static unsigned head(unsigned char* f, unsigned fc0, unsigned fc1)
{
    memset(f, 0, 26);
    f[0] = (unsigned char)fc0;
    f[1] = (unsigned char)fc1;
    memcpy(f + 4, CAR, 6);
    memcpy(f + 10, PHONE, 6);
    memcpy(f + 16, CAR, 6);
    return fc0 & 0x80 && (fc0 & 0x0c) == 8 ? 26 : 24;
}

static void key_message(const unsigned char* m, unsigned info, const unsigned char* data, unsigned n)   /* 2 or 4 */
{
    unsigned char f[300], *e = f + 32;
    const unsigned h = head(f, 0x08, 0x01);
    memcpy(f + h, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8);
    memset(e, 0, 99);
    e[0] = 1;
    e[1] = 3;
    e[3] = (unsigned char)(95 + n);
    e[4] = 2;
    e[5] = (unsigned char)(info >> 8);
    e[6] = (unsigned char)info;
    memcpy(e + 9, m + 9, 8);
    if (n)
        memcpy(e + 17, g_snonce, 32);
    e[98] = (unsigned char)n;
    if (n)
        memcpy(e + 99, data, n);
    wpa_mic(g_ptk, e, 99 + n, e + 81);
    to_car(f, 32 + 99 + n);
}

/* a frame of the car, under no lock of ours but one caller at a time (nbt_wifi.c's g_ap_m) */
static void from_car(const unsigned char* f, unsigned n)
{
    unsigned char d[1700];
    if (g_state == AWAY || is("deaf"))
        return;
    if (f[0] == 0xb0 && g_state == AUTH) {
        unsigned char a[200];
        unsigned k = head(a, 0x00, 0);
        memcpy(a + k, "\x11\x00\x0a\x00\x00", 5);
        a[k + 5] = (unsigned char)g_ssid_n;
        memcpy(a + k + 6, g_ssid, g_ssid_n);
        k += 6 + g_ssid_n;
        memcpy(a + k, g_rsn, 22);
        memcpy(a + k + 22, "\xdd\x07\x00\x50\xf2\x02\x00\x01\x00", 9);
        g_state = f[28] ? SCAN : ASSOC;
        if (!f[28])
            to_car(a, k + 31);
    } else if (f[0] == 0x10 && g_state == ASSOC)
        g_state = f[26] ? SCAN : WPA;
    else if (f[0] == 0xc0 || f[0] == 0xa0)
        g_state = SCAN;
    else if ((f[0] & 0x0c) == 8 && g_state >= WPA) {
        unsigned h = f[0] & 0x80 ? 26 : 24;
        if (f[1] & 0x40) {
            unsigned long long pn;
            int r;
            pthread_mutex_lock(&g_cm);
            r = ccmp_decrypt(g_ptk + 32, f, h, n, d, &pn);
            pthread_mutex_unlock(&g_cm);
            if (r < 0) {
                say("phone: a frame that cannot be read");
                return;
            }
            f = d;
            n = (unsigned)r;
        }
        if (n < h + 8)
            return;
        if (f[h + 6] == 0x88 && f[h + 7] == 0x8e) {
            unsigned char m[400];
            const unsigned k = n - h - 8;
            memcpy(m, f + h + 8, k);
            if (!(m[5] & 1)) {
                memset(g_snonce, 0x5c, 32);
                wpa_ptk(g_pmk, CAR, PHONE, m + 17, g_snonce, g_ptk);
                key_message(m, 0x010a, g_rsn, 22);
            } else {
                unsigned char mic[16], want[16];
                memcpy(mic, m + 81, 16);
                memset(m + 81, 0, 16);
                wpa_mic(g_ptk, m, k, want);
                if (memcmp(mic, want, 16)) {
                    say("phone: message 3 has a wrong MIC");
                    return;
                }
                key_message(m, 0x030a, 0, 0);
                g_pn = 0;
                g_state = ON;
            }
        } else if (g_state == ON) {
            unsigned char e[1700];
            memcpy(e, f + 4, 6);
            memcpy(e + 6, f + 16, 6);
            memcpy(e + 12, f + h + 6, n - h - 6);
            if (write(g_tap, e, 12 + n - h - 6) < 0)
                say("phone: tap: %s", strerror(errno));
        }
    }
}

static void* phone_run(void* arg)
{
    int wait = 0;
    (void)arg;
    for (;;) {
        unsigned char e[1700], p[1700], c[1700];
        const int near = is("phone") && g_ssid_n;
        ssize_t n;
        if (!near)
            g_state = AWAY;
        else if (g_state == AWAY)
            g_state = SCAN;
        if (near && g_state != ON && ++wait % 50 == 1) {   /* every 0.5 s from the start */
            unsigned char a[30];
            const unsigned k = head(a, 0xb0, 0);
            memcpy(a + k, "\0\0\1\0\0\0", 6);
            g_state = AUTH;
            to_car(a, k + 6);
        }
        for (n = 0; g_tap >= 0 && (n = read(g_tap, e, sizeof(e))) > 0;) {
            const unsigned h = head(p, 0x88, 0x01);
            if (g_state != ON || n < 14)
                continue;
            memcpy(p + 16, e, 6);
            memcpy(p + h, "\xaa\xaa\x03\x00\x00\x00", 6);
            memcpy(p + h + 6, e + 12, (size_t)n - 12);
            pthread_mutex_lock(&g_cm);
            n = ccmp_encrypt(g_ptk + 32, p, h, h + 6 + (unsigned)n - 12, ++g_pn, 0, c);
            pthread_mutex_unlock(&g_cm);
            if (n > 0)
                to_car(c, (unsigned)n);
        }
        usleep(g_state == ON ? 500 : 10000);
    }
    return 0;
}

/* ---- rtw88_nbt.h ---- */

int rtw88_nbt_start(struct wusb* u, int chip, const unsigned char* fw, unsigned size, unsigned channel, const char* country,
                    unsigned char mac[6])
{
    (void)u;
    say("stick: chip %d, firmware %u bytes (%02x), channel %u, %s", chip, size, fw[0], channel, country);
    memcpy(mac, CAR, 6);
    return 0;
}
int rtw88_nbt_beacon(const unsigned char* b, unsigned n)
{
    static int started;
    const char* key = getenv("FAKE_KEY_FILE");
    char pass[80] = "";
    FILE* f = fopen(key, "r");
    unsigned at;
    pthread_t t;
    if (f && fgets(pass, sizeof(pass), f))
        pass[strcspn(pass, "\n")] = 0;
    if (f)
        fclose(f);
    for (at = 36; at + 2 <= n; at += 2 + b[at + 1]) {
        if (b[at] == 0) {
            g_ssid_n = b[at + 1];
            memcpy(g_ssid, b + at + 2, g_ssid_n);
        }
        if (b[at] == 48)
            memcpy(g_rsn, b + at, 22);
    }
    if (!started++) {
        wpa_pmk(pass, g_ssid, g_ssid_n, g_pmk);
        pthread_create(&t, 0, phone_run, 0);
    }
    return 0;
}
void rtw88_nbt_beacon_enable(int on) { (void)on; }
int rtw88_nbt_tx(const unsigned char* f, unsigned n) { from_car(f, n); return 0; }
void rtw88_nbt_sta(const struct ap_sta* s, int joined) { (void)s; (void)joined; }
int rtw88_nbt_rx(void (*frame)(const unsigned char* f, unsigned n))
{
    unsigned char f[1700];
    unsigned n;
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_nsec += 100000000;
    if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; ++t.tv_sec; }
    pthread_mutex_lock(&g_m);
    while (!g_q_n)
        if (pthread_cond_timedwait(&g_c, &g_m, &t)) {
            pthread_mutex_unlock(&g_m);
            return is("plugged") ? 0 : -1;
        }
    n = g_q[g_q_at].n;
    memcpy(f, g_q[g_q_at].f, n);
    g_q_at = (g_q_at + 1) % 512;
    --g_q_n;
    pthread_mutex_unlock(&g_m);
    frame(f, n);
    return 1;
}
void rtw88_nbt_stop(void) {}
