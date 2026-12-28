/* nbt-carplay: CarPlay on iDrive 4 (NBT Evo), wireless or by cable. Runs next to nbt-aad, on hu-omap.
 * SPDX-License-Identifier: GPL-3.0-only
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 *
 *   nbt-aad --id4-bt run       the car's hotspot
 *   nbt-aad --id4-bt carplay   the Bluetooth link to the iPhone: /dev/nbtcp0; writes --cfg
 *   this program               iAP2 over that link (cp_iap2.c: the car's Apple chip, the hotspot's name and password), then
 *                              the iPhone comes over the hotspot (cp_airplay.c): picture and keys go through cp_link.c
 *   nbt-aad                    decoder, screen, controller
 * By cable (--usb): cp_wired.c; no hotspot and no Bluetooth link needed. The car's name and Bluetooth address are kept in
 * the state folder by the wireless run, so that the iPhone meets the same car.
 * nbt_carplay.c is the original NBT's program and not built here.
 *
 * usage: nbt-carplay --cfg FILE --state DIR [--dev /dev/nbtcp0] [--if uap0] [--port N] [--link-port 30569] [--nav FILE]
 *                    [--fps N] [--sound] [--dump FILE] [--name TEXT]
 *        nbt-carplay --usb --state DIR [--link-port 30569] [--nav FILE] [--fps N] [--dump FILE] [--name TEXT]
 * --cfg: lines ssid= key= channel= bt= (the car's Bluetooth address) name=
 * --port: else 8082, then 80 (the firewall lets the hotspot in on 80, 8082 and 8100; nbt-aad has 8100)
 * --sound: music, prompts, Siri and calls over CarPlay (cp_audio.c, cp_mic.c) instead of the car's Bluetooth. The sound is
 *          UDP, and the firewall lets UDP from the hotspot in on port 53 only, for the whole of the hotspot's network. The
 *          car's name server has that port on the hotspot's address (it answers the phones there), so CarPlay gets an
 *          address of its own next to it, <network>.2 (the car gives phones .100 to .110), in RAM only and taken away at the
 *          end. When anything of this fails, everything is as without --sound.
 *          --sound-address A, --sound-port N: tests, A is there already
 * --address-off: takes away an address that a killed nbt-carplay left behind (aa.sh)
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#ifdef __QNX__
#include <net/if_dl.h>
#endif
#include <netinet/in.h>
#ifdef __QNX__
#include <netinet/in_var.h>
#include <sys/ioctl.h>
#include <sys/sockio.h>
#endif
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>
#include "mbedtls/platform_time.h"
#include "psa/crypto.h"
#include "cp.h"
#include "cp_lockdown.h"
#include "cp_wired.h"

struct cp_options g_opt;
volatile int g_stop;

void cp_reached(int step)
{
    (void)step;
}

#ifdef MBEDTLS_PLATFORM_MS_TIME_ALT   /* the car: Mbed TLS does not know QNX's clock */
mbedtls_ms_time_t mbedtls_ms_time(void)
{
    return ms_now();
}
#endif

/* the name comes from the car's Bluetooth name (--cfg name=), so nobody asks for the VIN here */
int car_vin5(char out[6])
{
    out[0] = 0;
    return -1;
}
int car_vin_brand(void)
{
    return 0;
}

static void stopped(int s)
{
    (void)s;
    g_stop = 1;
}

/* ---- cp_iap2.c's stream: the Bluetooth link here, the cable's in cp_lockdown.c ---- */

static int g_cable;

struct stream {
    int fd;
};
static struct stream g_bt = {-1};

int stream_write(struct stream* s, const unsigned char* b, unsigned n)
{
    const long long end = ms_now() + 5000;
    if (g_cable)
        return carkit_write(s, b, n);
    while (n) {
        const ssize_t w = write(s->fd, b, n);
        if (w > 0) {
            b += w;
            n -= (unsigned)w;
            continue;
        }
        if (w < 0 && errno != EAGAIN && errno != EINTR)
            return -1;
        if (ms_now() >= end || g_stop)
            return -1;
        sleep_ms(5);
    }
    return 0;
}

/* Short sleeps instead of poll(): the driver's serial device may not support it, and tells the end of the link by an
 * error or by going away. */
int stream_read_some(struct stream* s, unsigned char* b, unsigned n, unsigned ms)
{
    const long long end = ms_now() + ms;
    if (g_cable)
        return carkit_read_some(s, b, n, ms);
    for (;;) {
        const ssize_t r = read(s->fd, b, n);
        if (r > 0)
            return (int)r;
        if (r < 0 && errno != EAGAIN && errno != EINTR)
            return -1;
        if (ms_now() >= end)
            return g_opt.input && access(g_opt.input, F_OK) ? -1 : 0;   /* the node went away */
        sleep_ms(10);
    }
}

static int link_open(const char* dev)
{
    struct termios t;
    const int fd = open(dev, O_RDWR | O_NONBLOCK | O_NOCTTY);
    if (fd < 0)
        return -1;
    if (!tcgetattr(fd, &t)) {   /* raw bytes */
        unsigned i;
        t.c_iflag = t.c_oflag = t.c_lflag = 0;
        t.c_cflag &= ~(CSIZE | PARENB);
        t.c_cflag |= CS8 | CREAD | CLOCAL;
        for (i = 0; i < NCCS; ++i)
            t.c_cc[i] = 0;
        t.c_cc[VMIN] = 1;
        tcsetattr(fd, TCSANOW, &t);
    }
    return fd;
}

/* ---- the hotspot ---- */

static char g_cfg[1024], g_ssid[64], g_key[80], g_btaddr[24], g_name[64], g_ip[24], g_mac[20];
static unsigned char g_mac_raw[6];

static void cfg_get(const char* key, char* out, unsigned size)
{
    const char* p = g_cfg;
    const size_t k = strlen(key);
    out[0] = 0;
    while (p && *p) {
        if (!strncmp(p, key, k) && p[k] == '=') {
            snprintf(out, size, "%.*s", (int)strcspn(p + k + 1, "\r\n"), p + k + 1);
            return;
        }
        p = strchr(p, '\n');
        if (p)
            ++p;
    }
}

/* the interface's IPv4 address and MAC; 0 = both there */
static int interface(const char* name)
{
    struct ifaddrs *a = 0, *i;
    int got = 0;
    if (getifaddrs(&a))
        return -1;
    for (i = a; i; i = i->ifa_next) {
        if (!i->ifa_addr || strcmp(i->ifa_name, name))
            continue;
        if (i->ifa_addr->sa_family == AF_INET && i->ifa_netmask &&   /* /32: our own second address */
            ((struct sockaddr_in*)i->ifa_netmask)->sin_addr.s_addr == 0xffffffffu)
            continue;
        if (i->ifa_addr->sa_family == AF_INET && !(got & 1)) {
            inet_ntop(AF_INET, &((struct sockaddr_in*)i->ifa_addr)->sin_addr, g_ip, sizeof(g_ip));
            got |= 1;
        }
#ifdef __QNX__
        if (i->ifa_addr->sa_family == AF_LINK && ((struct sockaddr_dl*)i->ifa_addr)->sdl_alen == 6) {
            memcpy(g_mac_raw, LLADDR((struct sockaddr_dl*)i->ifa_addr), 6);
            got |= 2;
        }
#else
        got |= 2;   /* PC tests: 00:00:00:00:00:00 */
#endif
    }
    freeifaddrs(a);
    snprintf(g_mac, sizeof(g_mac), "%02X:%02X:%02X:%02X:%02X:%02X", g_mac_raw[0], g_mac_raw[1], g_mac_raw[2],
             g_mac_raw[3], g_mac_raw[4], g_mac_raw[5]);
    return got == 3 ? 0 : -1;
}

/* ---- the second address for the sound (--sound) ---- */

#define ADDRESS_FILE CP_RAM "address"   /* "<interface> <address>" while it is there */
static char g_sound_ip[24];
static int g_alias;

#ifdef __QNX__
static void sin_set(struct sockaddr_in* a, in_addr_t ip)
{
    memset(a, 0, sizeof(*a));
    a->sin_len = sizeof(*a);
    a->sin_family = AF_INET;
    a->sin_addr.s_addr = ip;
}
#endif

static int alias_set(const char* name, const char* ip, int on)
{
#ifdef __QNX__
    const in_addr_t a = inet_addr(ip);
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    int r;
    if (s < 0 || a == INADDR_NONE)
        return -1;
    if (on) {
        struct in_aliasreq q;
        memset(&q, 0, sizeof(q));
        snprintf(q.ifra_name, sizeof(q.ifra_name), "%s", name);
        sin_set(&q.ifra_addr, a);
        sin_set(&q.ifra_mask, 0xffffffffu);
        r = ioctl(s, SIOCAIFADDR, &q);
    } else {
        struct ifreq q;
        memset(&q, 0, sizeof(q));
        snprintf(q.ifr_name, sizeof(q.ifr_name), "%s", name);
        sin_set((struct sockaddr_in*)&q.ifr_addr, a);
        r = ioctl(s, SIOCDIFADDR, &q);
    }
    if (r)
        say("nbt-carplay: address %s on %s: %s: %s", ip, name, on ? "not set" : "not taken away", strerror(errno));
    close(s);
    return r ? -1 : 0;
#else
    (void)name;
    (void)ip;
    (void)on;
    return -1;
#endif
}

/* also what a killed run left: only an address that ADDRESS_FILE names, never one of the car's */
static void address_off(void)
{
    char b[64], name[20], ip[24];
    const int n = file_read(ADDRESS_FILE, b, sizeof(b) - 1);
    b[n > 0 ? n : 0] = 0;
    if (sscanf(b, "%19s %23s", name, ip) == 2)
        alias_set(name, ip, 0);
    unlink(ADDRESS_FILE);
    g_alias = 0;
}

/* CarPlay's own address, UDP port and sound output; -1 = one of them is not to be had */
static int sound_prepare(const char* name, unsigned short udp)
{
    if (!g_sound_ip[0]) {
        unsigned a, b, c, d;
        char line[64];
        int n;
        if (sscanf(g_ip, "%u.%u.%u.%u", &a, &b, &c, &d) != 4)
            return -1;
        snprintf(g_sound_ip, sizeof(g_sound_ip), "%u.%u.%u.%u", a, b, c, d == 2 ? 3 : 2);
        n = snprintf(line, sizeof(line), "%s %s\n", name, g_sound_ip);
        file_write(ADDRESS_FILE, line, (unsigned)n);   /* first: a kill in between must not leave it unknown */
        if (alias_set(name, g_sound_ip, 1)) {
            unlink(ADDRESS_FILE);
            return -1;
        }
        g_alias = 1;
    }
    if (net_bind_to(g_sound_ip) || net_share_udp(udp)) {
        say("nbt-carplay: UDP port %u on %s is not to be had", udp, g_sound_ip);
        return -1;
    }
    if (audio_start()) {
        say("nbt-carplay: no sound output for CarPlay");
        return -1;
    }
    say("nbt-carplay: CarPlay's sound and calls come here, over %s, UDP port %u", g_sound_ip, udp);
    return 0;
}

static void* watch(void* arg)
{
    (void)arg;
    while (!g_stop) {
        if (airplay_connected())
            airplay_home_poll();
        airplay_night_poll();
        input_poll(ms_now());
        sleep_ms(200);
    }
    return 0;
}

static int usage(void)
{
    fprintf(stderr, "usage: nbt-carplay --cfg FILE --state DIR [--dev PATH] [--if NAME] [--port N] [--link-port N] "
                    "[--nav FILE] [--fps N] [--sound] [--dump FILE] [--name TEXT]\n"
                    "       nbt-carplay --usb --state DIR [--link-port N] [--nav FILE] [--fps N] [--dump FILE] [--name TEXT]\n"
                    "       nbt-carplay --chip\n");
    return 2;
}

/* --chip: one signature from the Apple chip, checked on the PC against the certificate; no iPhone, nothing started */
static int chip_check(void)
{
    unsigned char challenge[32], sig[256];
    const unsigned char* cert;
    unsigned n = 0, sn = sizeof(sig), i, cn;
    unsigned long long t;
    if (cp_random_init() || acp_open() || acp_cert(&cert, &n)) {
        say("chip: no answer");
        return 1;
    }
    cn = acp_major() == 2 ? 20 : 32;
    cp_random(challenge, cn);
    t = ms_now();
    if (acp_sign(challenge, cn, sig, &sn)) {
        say("chip: it does not sign");
        return 1;
    }
    say("chip: version %d, signature of %u bytes in %u ms", acp_major(), sn, (unsigned)(ms_now() - t));
    printf("certificate ");
    for (i = 0; i < n; ++i) printf("%02x", cert[i]);
    printf("\nchallenge ");
    for (i = 0; i < cn; ++i) printf("%02x", challenge[i]);
    printf("\nsignature ");
    for (i = 0; i < sn; ++i) printf("%02x", sig[i]);
    printf("\n");
    return 0;
}

/* into the state folder, when it is not there already (known_car) */
static void keep(const char* name, const char* text)
{
    char b[80];
    const int n = state_read(name, b, sizeof(b));
    if (n != (int)strlen(text) || memcmp(b, text, (size_t)n))
        state_write(name, text, (unsigned)strlen(text));
}

/* the car's Bluetooth address and name for the cable: as the last wireless run had them, else the car's own file */
static void known_car(void)
{
    static const char* const files[] = {BDADDR_FILE, "/fs/sda1/opt/conn/bdaddr.txt"};
    static char bt[18];
    unsigned k;
    int n = state_read("car.bt", g_btaddr, sizeof(g_btaddr) - 1);
    g_btaddr[n > 0 ? n : 0] = 0;
    if (!bt_address_parse(g_btaddr, g_opt.bt_mac, bt))
        g_opt.bt_address = bt;
    for (k = 0; !g_opt.bt_address && k < sizeof(files) / sizeof(files[0]); ++k)
        if (!bt_address_read(files[k], g_opt.bt_mac, bt))
            g_opt.bt_address = bt;
    say("nbt-carplay: the car's Bluetooth address: %s", g_opt.bt_address ? "known" : "not known, the iPhone gets a made-up one");
    n = state_read("car.name", g_name, sizeof(g_name) - 1);
    g_name[n > 0 ? n : 0] = 0;
    if (!g_opt.name && g_name[0])
        g_opt.name = g_name;
}

static int start_parts(void)
{
    (void)car_name();
    if (cp_random_init() || psa_crypto_init() != PSA_SUCCESS) {
        say("nbt-carplay: no random numbers");
        return -1;
    }
    if (acp_open()) {
        say("nbt-carplay: the Apple chip does not answer");
        return -1;
    }
    airplay_identity();
    return 0;
}

int main(int argc, char** argv)
{
    static const unsigned short ports[] = {8082, 80};
    const char *cfg = 0, *ifname = "uap0";
    struct iap2_carplay cp;
    char channel[8];
    unsigned short port = 0, udp = 53;
    const char* address = g_ip;
    pthread_t t;
    unsigned k;
    int i, n, told = 0, session = 0;
    setvbuf(stdout, 0, _IOLBF, 0);
    g_opt.width = 1280;
    g_opt.height = 480;
    g_opt.fps = 30;
    g_opt.width_mm = 243;
    g_opt.height_mm = 91;
    g_opt.input = "/dev/nbtcp0";   /* here: the Bluetooth link */
    g_opt.link_port = 30569;
    g_opt.telephony = 1;
    g_opt.wireless = 1;
    g_opt.media_out = "input_stereo_3";   /* the browser's: cp_audio.c, "iDrive 4" */
    {   /* NBT_MINI=1 in the file "settings": a MINI's screen hides the sides (cp_airplay.c) */
        const char* m = getenv("NBT_MINI");
        g_opt.mini = m && !strcmp(m, "1");
        m = getenv("NBT_DRIVER_SIDE");   /* the menu's Settings page, by aa.sh; the car brand is the file car.brand (CP_FOLDER) */
        g_opt.right_hand_drive = m && !strcmp(m, "right");
    }
    if (argc == 2 && !strcmp(argv[1], "--chip"))
        return chip_check();
    if (argc == 2 && !strcmp(argv[1], "--address-off")) {
        address_off();
        return 0;
    }
    for (i = 1; i < argc; ++i) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : 0;
        if (!strcmp(a, "--sound")) {
            g_opt.audio = g_opt.mic = 1;
            continue;
        }
        if (!strcmp(a, "--usb") || !strcmp(a, "--usb-session")) {
            g_cable = 1;
            session |= a[5] != 0;
            continue;
        }
        if (!v)
            return usage();
        ++i;
        if (!strcmp(a, "--cfg")) cfg = v;
        else if (!strcmp(a, "--state")) g_opt.state_dir = v;
        else if (!strcmp(a, "--dev")) g_opt.input = v;
        else if (!strcmp(a, "--if")) ifname = v;
        else if (!strcmp(a, "--port")) port = (unsigned short)atoi(v);
        else if (!strcmp(a, "--sound-address")) snprintf(g_sound_ip, sizeof(g_sound_ip), "%s", v);
        else if (!strcmp(a, "--sound-port")) udp = (unsigned short)atoi(v);
        else if (!strcmp(a, "--link-port")) g_opt.link_port = (unsigned short)atoi(v);
        else if (!strcmp(a, "--nav")) g_opt.nav_state = v;
        else if (!strcmp(a, "--fps")) g_opt.fps = atoi(v);
        else if (!strcmp(a, "--dump")) g_opt.dump = v;
        else if (!strcmp(a, "--name")) g_opt.name = v;
        else return usage();
    }
    if ((!cfg && !g_cable) || !g_opt.state_dir || g_opt.fps < 15 || g_opt.fps > 60 || !g_opt.link_port)
        return usage();
    signal(SIGTERM, stopped);
    signal(SIGINT, stopped);
    signal(SIGPIPE, SIG_IGN);
    if (g_cable && !session)
        return wired_service(argc, argv);
    say("nbt-carplay: %dx%d at %d fps, state in %s", g_opt.width, g_opt.height, g_opt.fps, g_opt.state_dir);
    if (g_cable) {
        g_opt.audio = g_opt.mic = g_opt.wireless = 0;
        g_opt.power_ma = 100;   /* 1000 dropped the iPhone off USB on the NBT; 100 is good there */
        known_car();
        return start_parts() ? 1 : wired_session();
    }
    for (;;) {   /* the Bluetooth helper writes the file once everything is ready; then the hotspot has its address */
        n = file_read(cfg, g_cfg, sizeof(g_cfg) - 1);
        g_cfg[n > 0 ? n : 0] = 0;
        cfg_get("ssid", g_ssid, sizeof(g_ssid));
        cfg_get("key", g_key, sizeof(g_key));
        cfg_get("channel", channel, sizeof(channel));
        cfg_get("bt", g_btaddr, sizeof(g_btaddr));
        cfg_get("name", g_name, sizeof(g_name));
        if (g_ssid[0] && g_key[0] && atoi(channel) > 0 && !interface(ifname))
            break;
        if (g_stop)
            return 0;
        if (!told++)
            say("nbt-carplay: waiting for the hotspot (%s, %s)", cfg, ifname);
        sleep_ms(500);
    }
    {
        static char bt[18];
        if (bt_address_parse(g_btaddr, g_opt.bt_mac, bt))
            say("nbt-carplay: no Bluetooth address of the car: the iPhone may refuse the wireless link");
        else {
            g_opt.bt_address = bt;
            keep("car.bt", bt);
        }
    }
    if (g_name[0])
        keep("car.name", g_name);
    if (!g_opt.name && g_name[0])
        g_opt.name = g_name;
    g_opt.device_id = g_mac;
    if (start_parts())
        return 1;
    if (net_init())
        return 1;
    address_off();
    if (g_opt.audio && sound_prepare(ifname, udp)) {
        say("nbt-carplay: sound and calls stay with the car's Bluetooth");
        audio_stop();
        g_opt.audio = g_opt.mic = 0;
        address_off();
        g_sound_ip[0] = 0;
    }
    if (g_opt.audio)
        address = g_sound_ip;
    if (net_bind_to(address))
        return 1;
    net_share_port(1);
    if (port)
        n = airplay_start(port);
    else
        for (n = -1, k = 0; n && k < sizeof(ports) / sizeof(ports[0]); ++k)
            n = airplay_start(port = ports[k]);
    if (n || link_start() || pthread_create(&t, 0, watch, 0)) {
        if (g_alias)
            address_off();
        return 1;
    }
    say("nbt-carplay: hotspot \"%s\" channel %s, %s:%u, %s", g_ssid, channel, address, port, g_mac);
    memset(&cp, 0, sizeof(cp));
    cp.wireless = 1;
    cp.address = address;
    cp.port = port;
    cp.mac = g_mac;
    cp.public_key = airplay_public_hex();
    cp.source_version = SOURCE_VERSION;
    cp.ssid = g_ssid;
    cp.passphrase = g_key;
    cp.channel = (unsigned)atoi(channel);
    memcpy(cp.bssid, g_mac_raw, 6);
    say("nbt-carplay: ready, waiting for an iPhone (%s)", g_opt.input);
    while (!g_stop) {
        g_bt.fd = link_open(g_opt.input);
        if (g_bt.fd < 0) {
            sleep_ms(200);
            continue;
        }
        say("nbt-carplay: Bluetooth link to a phone is up");
        if (!airplay_connected())
            cp_step_over();   /* what an earlier try left */
        n = iap2_run(&g_bt, &cp);
        close(g_bt.fd);
        g_bt.fd = -1;
        audio_media_resume();   /* nobody tells any more when music plays again: none of it is held back from here on */
        say("nbt-carplay: Bluetooth part over (%s)%s", n ? "failed" : "ok",
            airplay_connected() ? ", CarPlay goes on over the hotspot" : "");
        for (k = 0; k < (n ? 25u : 5u) && !g_stop; ++k)
            sleep_ms(200);
    }
    audio_stop();
    if (g_alias)
        address_off();
    say("nbt-carplay: over");
    return 0;
}
