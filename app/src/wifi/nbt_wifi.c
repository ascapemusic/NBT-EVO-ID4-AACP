/* nbt-wifi on iDrive 4 (NBT Evo): an access point of our own on a USB Wi-Fi stick (wifi_ids.h), for cars without a Wi-Fi
 * antenna. Wireless Android Auto and CarPlay use it in place of the car's hotspot (Connection: Wi-Fi adapter). On hu-omap.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 *
 *   wifi_usb.c         the stick (QNX usbdi): registers, bulk pipes, plugged / unplugged
 *   rtwn/rtwn_r21au.c  the RTL8821AU, ported from FreeBSD rtwn: firmware, MAC / BB / RF, channel, beacon queue
 *   rtwn/rtwn_r88eu.c  the RTL8188EUS (2.4 GHz only), from FreeBSD rtwn too, behind wifi_drv.h
 *   rtw88/, rtw89/, mt76/   Linux's drivers for Realtek's Wi-Fi 5 and 6 and MediaTek's sticks, unchanged, each with a *_glue.c
 *                      that drives it as mac80211 does
 *   wifi_ap.c          the access point: beacons, association, WPA2-PSK (CCMP), power save
 *   wifi_dhcp.c        DHCP for the phone: 192.168.105.10..99, the car is 192.168.105.1
 *   wifi_relay.c       Android Auto: the phone's connection to port 8100, handed on to nbt-aad on 127.0.0.1:8100
 *   wifi_link.c        the link to nbt-carplay (127.0.0.1:30571): all other Ethernet frames both ways, the access point's data
 *
 * The network is this program's alone: the car's network stack, firewall and hotspot do not know it. aa.sh starts it, and
 * again when it ends by itself. It waits for the stick (also plugged in later), brings the access point up, and when the
 * stick goes (unplugged, an error) takes it down and waits again. While it is up WIFI_AP_FILE tells the Bluetooth helper
 * (id4_bt.cpp) what to give the phones. One phone at a time is on the network.
 * NBT differences: no Wi-Fi module of the unit's own (--onboard), no VIN, nothing of BMW's is patched: a stick that is Wi-Fi
 * and Bluetooth in one may not work, as the unit's USB stack may take only its first function.
 *
 * usage: nbt-wifi [--dir FOLDER] [--conf FILE] [--firmware FILE] [--port N] [--aa-port N] | --probe | --ids
 *   --dir      wifi.conf, wifi.psk and the folder wifi with the firmware (WIFI_DIR)
 *   --probe    lists the stick the USB stack reports (2 s) and ends
 *   --ids      the known sticks, one per line; needs no head unit
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#ifdef __QNX__
#include <sys/neutrino.h>
#endif
#include <time.h>
#include <unistd.h>
#include "mbedtls/sha256.h"
#include "rtw88/rtw88_nbt.h"
#include "rtwn/rtwn_port.h"
#include "bt_address.h"
#include "wifi_ap.h"
#include "wifi_conf.h"
#include "wifi_dhcp.h"
#include "wifi_health.h"
#include "wifi_ids.h"
#include "wifi_drv.h"
#include "wifi_link.h"
#include "wifi_os.h"
#include "wifi_relay.h"
#include "wifi_usb.h"

/* the sticks of wifi_ids.h, in wifi_usb.c's form (filled in main) */
struct wusb_id WUSB_IDS[sizeof(WIFI_STICKS) / sizeof(WIFI_STICKS[0])];
/* The 2.4 GHz channel of a stick that has no 5 GHz */
#define CHANNEL_24 6
/* BMW's media launcher (vdev-medialaunch) probes a USB device it does not know 2 to 3 s after it appears, with a USB
 * reset (usbd_reset_device; seen on an NBT 2026-12-16, three plug-ins of the T3U: in rtw88's first second of starting it). An
 * rtw88 stick is left alone till then, so that the reset does not fall into the start that loads its firmware. */
#define LAUNCHER_MS 5000
static const char* g_dir = WIFI_DIR;
/* the firmware: rtwn's, rtw88's (WUSB_IDS[].rtw88). firmware/make_pack.py reads this table */
#define FIRMWARE_PACK "wifi-firmware.pack"
static const struct {
    int chip;
    const char* name;   /* as the chip's driver asks for it (request_firmware) */
    const char* file;
    unsigned size;
    const char* sha256;
    int packed;         /* 1: in FIRMWARE_PACK; 0: not in our package, a file of its own */
} FIRMWARE[] = {
    {0, "rtl8821aufw.bin", "rtl8821aufw.bin", 27804u, "3655d83ca6c56ed934f86402c9e3452e4b329ec970b1b07be8c52281a4f55df3", 1},
    {1, "rtw88/rtw8822b_fw.bin", "rtw8822b_fw.bin", 161240u, "a72da690597bfa99d8eb6fc2ab090d18d8ad92ac2befd35db1c9e3662d8d8418", 1},
    {2, "rtw88/rtw8821c_fw.bin", "rtw8821c_fw.bin", 139472u, "2ef409bc418549fcf294061dd0cae1fc22fd9da79b60524950b25de18732f3f0", 1},
    {3, "rtw88/rtw8812a_fw.bin", "rtw8812a_fw.bin", 27030u, "abdcca4e8bf76ebfba23d433de310ffefebd0ff9d01990639d4cd9602b32b71a", 1},
    {4, "rtw88/rtw8814a_fw.bin", "rtw8814a_fw.bin", 68320u, "aa6bf9d62b2d2d8a37254fd6d917ba2839888cdedc21850d4481874cb1d3d7cb", 1},
    {5, "rtw88/rtw8822c_fw.bin", "rtw8822c_fw.bin", 202600u, "3deecb31210986d98cdbfb000391e08d602a6eee4ffc883969faa2b907ab03ba", 1},
    {6, "rtw89/rtw8851b_fw-1.bin", "rtw8851b_fw-1.bin", 1408706u, "1c4ccb5fa06bf5649146025e95993db66876a1fbc0bd766ec05686587f69c1b7", 0},
    {7, "rtw89/rtw8852a_fw-1.bin", "rtw8852a_fw-1.bin", 1958648u, "fdb5513cf7372440d7980a61aa4b753b192b056734a978458ae4a4ef7f4b2c1e", 0},
    {8, "rtw89/rtw8852b_fw-2.bin", "rtw8852b_fw-2.bin", 1594394u, "0b8b054e2e4ac0a5643bb13ad4618d0f1f369a02720602afb9ff0c8ec987aaba", 0},
    {9, "rtw89/rtw8852c_fw-2.bin", "rtw8852c_fw-2.bin", 2720246u, "e988277807b3b5e7e9c695bad12c5c6a08488f3d787091208c680813585845f3", 0},
    {10, "mediatek/mt7610u.bin", "mt7610u.bin", 80288u, "5a4268e9021bb587426ba624b425f1e660bfc82cd63b36ad3ce6fb9ce6751760", 1},
    {11, "mt7662_rom_patch.bin", "mt7662_rom_patch.bin", 26350u, "6f0e871268f6e4d99196d90d89bcc09fe493d010366260a2cfcaa5dd66095f8c", 1},
    {11, "mt7662.bin", "mt7662.bin", 81908u, "f7e52492f58088cae50e51a54cca68e4abc5b74f7d0b6b731dbb4c04465a94b6", 1},
    {12, "mediatek/WIFI_MT7961_patch_mcu_1_2_hdr.bin", "WIFI_MT7961_patch_mcu_1_2_hdr.bin", 92192u, "66adf9aef58a44ae8d3b572f81eb8d9c7ca7a67e72d2367ae9c2972a080d7935", 0},
    {12, "mediatek/WIFI_RAM_CODE_MT7961_1.bin", "WIFI_RAM_CODE_MT7961_1.bin", 888788u, "2a4718927c29a557463a42b7cb79172dac985bf4a2d9889c61c8c1defece48b8", 0},
    {13, "mediatek/mt7925/WIFI_MT7925_PATCH_MCU_1_1_hdr.bin", "WIFI_MT7925_PATCH_MCU_1_1_hdr.bin", 188192u, "c880a125a2928087fe3ac8a57798aff22a26ea2c57cf55f8c8cea4f1410354e5", 0},
    {13, "mediatek/mt7925/WIFI_RAM_CODE_MT7925_1_1.bin", "WIFI_RAM_CODE_MT7925_1_1.bin", 1391224u, "968a760775503fdc695b8e62b8a82251feb3fa791b9feda38486b6c6a6c24a07", 0},
    {14, "rtl8188eufw.bin", "rtl8188eufw.bin", 13904u, "1241ddbfc87f0495e0bf09d8b94c94680b60a3d8eeab89462b3c4d8d3e8a1ee0", 1}};

/* the Linux drivers' sticks through one table of calls: rtw88's (upstream's rtw88_nbt.h), rtw89's and mt76's
 * (wifi_drv.h; weak: a family not linked in is reported as such) */
static int rtw88_start(struct wusb* u, int chip, const struct wifi_fw* fw, unsigned nfw, unsigned channel,
                       const char* country, unsigned char mac[6])
{
    return nfw ? rtw88_nbt_start(u, chip, fw[0].data, fw[0].size, channel, country, mac) : -1;
}
static const struct wifi_drv rtw88_drv = {"rtw88", rtw88_start, rtw88_nbt_beacon, rtw88_nbt_tx, rtw88_nbt_sta, rtw88_nbt_rx, rtw88_nbt_stop};
#pragma weak rtw89_drv
#pragma weak mt76_drv
#pragma weak r88eu_drv
static const struct wifi_drv* g_drv = &rtw88_drv;
static const struct wifi_drv* drv_of(int chip)
{
    return chip == WIFI_CHIP_R88EU ? &r88eu_drv : chip >= WIFI_CHIP_MT76 ? &mt76_drv : chip >= WIFI_CHIP_RTW89 ? &rtw89_drv : &rtw88_drv;
}

static volatile int g_stop;
static pthread_mutex_t g_log = PTHREAD_MUTEX_INITIALIZER;
static unsigned g_log_new;   /* bytes since log_again() has looked: a flood of frames writes a lot in 30 s */
static void log_again_locked(void);

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void say(const char* fmt, ...)
{
    struct timespec ts;
    va_list ap;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    pthread_mutex_lock(&g_log);
    printf("%5ld.%03ld ", (long)ts.tv_sec % 100000, ts.tv_nsec / 1000000);
    va_start(ap, fmt);
    g_log_new += 11u + (unsigned)vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
    if (g_log_new >= 256u * 1024u)
        log_again_locked();
    pthread_mutex_unlock(&g_log);
}

static long long ms_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int random_bytes(unsigned char* out, unsigned n)
{
    static volatile int told;
    int fd = open("/dev/urandom", O_RDONLY);
    unsigned got = 0;
    if (fd < 0)
        fd = open("/dev/random", O_RDONLY);
    while (fd >= 0 && got < n) {
        const ssize_t r = read(fd, out + got, n - got);
        if (r <= 0)
            break;
        got += (unsigned)r;
    }
    if (fd >= 0)
        close(fd);
    if (got < n) {   /* not expected on the unit: the clock as a last resort */
        unsigned long long x = (unsigned long long)ms_now() * 6364136223846793005ULL + (unsigned long long)getpid();
        for (; got < n; ++got) {
            x = x * 6364136223846793005ULL + 1442695040888963407ULL;
            out[got] = (unsigned char)(x >> 56);
        }
        if (!told) {
            told = 1;
            say("wifi: no random numbers from the system: the clock is used, which can be guessed");
        }
        return -1;
    }
    return 0;
}

/* a phone's for the log: its end only */
static const char* mac_end(const unsigned char* m, char* b)
{
    sprintf(b, "..:%02x:%02x", m[4], m[5]);
    return b;
}

static const char* mac_text(const unsigned char* m, char* b)
{
    sprintf(b, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    return b;
}

/* ---- the chip (rtwn_port.h's hooks) ---- */

static struct rtwn_softc g_sc;
static struct wusb* g_usb;
static int g_rtw88;   /* the stick in use is rtw88's */

static void chip_log(const char* who, const char* fmt, va_list a)
{
    char b[256];
    size_t n;
    vsnprintf(b, sizeof(b), fmt, a);
    n = strlen(b);
    while (n && b[n - 1] == '\n')
        b[--n] = 0;
    say("%s: %s", who, b);
}

void rtwn_log(const char* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    chip_log("rtwn", fmt, a);
    va_end(a);
}

void rtw88_log(const char* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    chip_log("rtw88", fmt, a);
    va_end(a);
}

int rtwn_usb_write_region_1(struct rtwn_softc* sc, uint16_t addr, uint8_t* buf, int len)
{
    const int rc = wusb_reg((struct wusb*)sc->usb, 0, addr, buf, (unsigned)len);
    if (rc == ENXIO)
        sc->gone = 1;
    return rc;
}

int rtwn_usb_read_region_1(struct rtwn_softc* sc, uint16_t addr, uint8_t* buf, int len)
{
    const int rc = wusb_reg((struct wusb*)sc->usb, 1, addr, buf, (unsigned)len);
    if (rc == ENXIO)
        sc->gone = 1;
    return rc;
}

void rtwn_delay(struct rtwn_softc* sc, int usec)
{
    (void)sc;
    wusb_spin_us((unsigned)usec);
}

/* rtwn_usb_setup_endpoints(): management frames and beacons on the first bulk-out pipe, best-effort data on the third
 * (with three or four), else on the first */
int rtwn_r21au_send(struct rtwn_softc* sc, int pipe, const uint8_t* buf, int len)
{
    struct wusb* u = (struct wusb*)sc->usb;
    const unsigned n = wusb_nout(u);
    const unsigned i = pipe == 1 && n >= 3 ? 2 : 0;
    const int rc = wusb_out(u, i, buf, (unsigned)len, 1000);
    if (rc == ENXIO)
        sc->gone = 1;
    return rc;
}

/* ---- the link to nbt-carplay ---- */

static unsigned g_port = WIFI_LINK_PORT;
static pthread_mutex_t g_link_m = PTHREAD_MUTEX_INITIALIZER;
static int g_client = -1;
static struct wl_up g_up;          /* the access point's data while it is up */
static volatile int g_up_valid;
static unsigned char g_sta_mac[6];
static volatile int g_sta_joined;
static unsigned char g_lease[10];
static volatile int g_lease_valid;

/* What goes to nbt-carplay waits here for link_writer(): the thread that reads the
 * stick never waits for that program (valinet/nbt-aacp 50397347: the socket holds little, and the stick has to keep what it
 * receives meanwhile, the smallest ones in 9 KB) */
#define LINKQ (512u * 1024u)
#define LINKQ_KEEP 8192u   /* of it for the other records when frames have filled it */
static unsigned char g_lq[LINKQ];
static unsigned g_lq_at, g_lq_n, g_lq_most, g_lq_dropped;   /* with g_link_m; the most and the dropped of these 30 s */
static pthread_cond_t g_lq_c = PTHREAD_COND_INITIALIZER;
static pthread_mutex_t g_send_m = PTHREAD_MUTEX_INITIALIZER;   /* a send in link_writer(); taken after g_link_m */

static void link_send(unsigned type, const void* p, unsigned n)
{
    unsigned char b[3 + WL_MAX];
    const unsigned k = wl_put(b, sizeof(b), type, p, n);
    pthread_mutex_lock(&g_link_m);
    if (g_client >= 0 && k) {
        if (g_lq_n + k > LINKQ - (type == WL_FRAME_TO_STACK ? LINKQ_KEEP : 0))
            ++g_lq_dropped;
        else {
            const unsigned at = (g_lq_at + g_lq_n) % LINKQ, i = k < LINKQ - at ? k : LINKQ - at;
            memcpy(g_lq + at, b, i);
            memcpy(g_lq, b + i, k - i);
            g_lq_n += k;
            if (g_lq_n > g_lq_most)
                g_lq_most = g_lq_n;
            pthread_cond_signal(&g_lq_c);
        }
    }
    pthread_mutex_unlock(&g_link_m);
}

/* This thread runs before the head unit's pages and the picture's decoding (10 and 11): what the stick has received or is
 * to send does not wait for them. The sound's thread has 18, the USB stack 21 */
static void before_others(int prio)
{
    struct sched_param p;
    int policy;
    if (!pthread_getschedparam(pthread_self(), &policy, &p)) {
        p.sched_priority = prio;
        pthread_setschedparam(pthread_self(), SCHED_RR, &p);
    }
}

static void* link_writer(void* arg)
{
    static unsigned char b[16384];
    (void)arg;
    before_others(19);
    for (;;) {
        unsigned n, at = 0;
        int c;
        pthread_mutex_lock(&g_link_m);
        while (!g_lq_n || g_client < 0)
            pthread_cond_wait(&g_lq_c, &g_link_m);
        c = g_client;
        n = g_lq_n < LINKQ - g_lq_at ? g_lq_n : LINKQ - g_lq_at;
        if (n > sizeof(b))
            n = sizeof(b);
        memcpy(b, g_lq + g_lq_at, n);
        g_lq_at = (g_lq_at + n) % LINKQ;
        g_lq_n -= n;
        pthread_mutex_lock(&g_send_m);
        pthread_mutex_unlock(&g_link_m);
        while (at < n) {
            const ssize_t r = send(c, b + at, n - at, 0);
            if (r <= 0) {
                if (r < 0 && errno == EINTR)
                    continue;
                shutdown(c, SHUT_RDWR);   /* link_thread() closes it */
                break;
            }
            at += (unsigned)r;
        }
        pthread_mutex_unlock(&g_send_m);
    }
    return 0;
}

/* before the program ends: what waits is still sent */
static void link_flush(void)
{
    int i, n = 1;
    for (i = 0; i < 25 && n; ++i) {
        usleep(20000);
        pthread_mutex_lock(&g_link_m);
        n = g_client >= 0 && g_lq_n;
        pthread_mutex_unlock(&g_link_m);
    }
}

/* the largest buffer the stack gives a socket (it refuses more than its limit altogether) */
static void socket_room(int s, int what)
{
    int n;
    for (n = 262144; n >= 32768 && setsockopt(s, SOL_SOCKET, what, &n, sizeof(n)); n -= 32768) {
    }
}

/* for the Bluetooth helper; gone when the access point goes down. /dev/shmem has no rename: one write, "end" last */
static void ap_file(int up)
{
    char m[18], text[300];
    int f, n;
    unlink(WIFI_AP_FILE);
    if (!up)
        return;
    n = snprintf(text, sizeof(text), "ssid=%s\nkey=%s\nchannel=%u\nbssid=%s\nend\n", g_up.ssid, g_up.passphrase, g_up.channel,
                 mac_text(g_up.bssid, m));
    f = open(WIFI_AP_FILE, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (f < 0 || write(f, text, (size_t)n) != n)
        say("wifi: %s could not be written: %s: the phones do not get the network", WIFI_AP_FILE, strerror(errno));
    if (f >= 0)
        close(f);
}

/* days without a restart must not fill the memory: the log starts again at 1 MB (as src/ram_log.hpp) */
static void log_again_locked(void)
{
    struct stat st;
    g_log_new = 0;
    fflush(stdout);
    if (!fstat(1, &st) && S_ISREG(st.st_mode) && st.st_size >= 1024 * 1024 && !ftruncate(1, 0)) {
        lseek(1, 0, SEEK_SET);
        printf("[Log] 1 MB was full: started again\n");
    }
}

static void log_again(void)
{
    pthread_mutex_lock(&g_log);
    log_again_locked();
    pthread_mutex_unlock(&g_log);
}

static void link_up_send(void)
{
    unsigned char b[200];
    unsigned k = 0;
    pthread_mutex_lock(&g_link_m);
    if (g_up_valid)
        k = wl_up_put(b, sizeof(b), &g_up);
    pthread_mutex_unlock(&g_link_m);
    if (k)
        link_send(WL_LINK_UP, b + 3, k - 3);
}

/* ---- the access point ---- */

static pthread_mutex_t g_ap_m = PTHREAD_MUTEX_INITIALIZER;
static struct ap g_ap;
static struct dhcp_server g_dhcp;
static volatile int g_beacon_dirty;
static struct ieee80211_channel g_chan;

static int ap_send(void* ctx, const unsigned char* f, unsigned n, int mgmt, int mcast, unsigned rate, int sgi)
{
    unsigned char b[RTWN_TX_DESC_SIZE + 2400];
    (void)ctx;
    if (g_rtw88)
        return g_drv->tx(f, n);   /* rate and guard interval: the firmware's rate adaptation */
    if ((unsigned)g_sc.txdesc_len + n > sizeof(b) || g_sc.gone)
        return -1;
    rtwn_r21au_tx_desc(&g_sc, b, (int)n, mgmt, mcast, (uint8_t)rate, sgi);
    memcpy(b + g_sc.txdesc_len, f, n);
    return rtwn_r21au_send(&g_sc, mgmt ? 0 : 1, b, g_sc.txdesc_len + (int)n) ? -1 : 0;
}

static void ap_to_stack(void* ctx, const unsigned char* eth, unsigned n)
{
    unsigned char out[600], leased[4];
    unsigned out_n = 0;
    char log[160];
    (void)ctx;
    if (dhcp_input(&g_dhcp, eth, n, ms_now(), out, sizeof(out), &out_n, log, sizeof(log), leased)) {
        if (log[0])
            say("wifi: %s", log);
        if (out_n)
            ap_from_stack(&g_ap, out, out_n);   /* within ap_rx, under g_ap_m */
        if (leased[0]) {
            unsigned char l[10];
            memcpy(l, eth + 6, 6);
            memcpy(l + 6, leased, 4);
            pthread_mutex_lock(&g_link_m);
            memcpy(g_lease, l, 10);
            g_lease_valid = 1;
            pthread_mutex_unlock(&g_link_m);
            link_send(WL_LEASE, l, 10);
        }
        return;
    }
    {
        const int whose = frame_for(eth, n, RELAY_PORT);
        if (whose & FRAME_RELAY)
            relay_frame(eth, n);
        if (whose & FRAME_CARPLAY)
            link_send(WL_FRAME_TO_STACK, eth, n);
    }
}

/* the relay's lwIP -> the phone */
static void relay_to_air(const unsigned char* f, unsigned n)
{
    if (!g_up_valid)
        return;
    pthread_mutex_lock(&g_ap_m);
    ap_from_stack(&g_ap, f, n);
    pthread_mutex_unlock(&g_ap_m);
}

static void ap_event(void* ctx, int ev, const unsigned char mac[6], unsigned arg)
{
    char m[18];
    unsigned char b[8];
    (void)ctx;
    if (ev == AP_BEACON_CHANGED) {
        g_beacon_dirty = 1;
    } else if (ev == AP_JOINED) {
        say("wifi: station %s joined (AID %u)", mac_end(mac, m), arg);
        if (g_rtw88)
            g_drv->sta(&g_ap.sta, 1);   /* mac80211's sta_add: rate adaptation, media status */
        else
            rtwn_r21au_media_status(&g_sc, 2, 1);   /* rtwn_newassoc(): the firmware's MSR report for its macid */
    } else if (ev == AP_CONNECTED) {
        say("wifi: station %s joined, handshake done", mac_end(mac, m));
        pthread_mutex_lock(&g_link_m);
        memcpy(g_sta_mac, mac, 6);
        g_sta_joined = 1;
        pthread_mutex_unlock(&g_link_m);
        link_send(WL_STA_JOINED, mac, 6);
    } else if (ev == AP_LEFT) {
        say("wifi: station %s left (reason %u)", mac_end(mac, m), arg);
        pthread_mutex_lock(&g_link_m);
        g_sta_joined = 0;
        g_lease_valid = 0;
        pthread_mutex_unlock(&g_link_m);
        if (g_rtw88)
            g_drv->sta(&g_ap.sta, 0);
        else if (!g_sc.gone)
            rtwn_r21au_media_status(&g_sc, 2, 0);   /* rtwn_node_free() */
        memcpy(b, mac, 6);
        b[6] = (unsigned char)(arg >> 8);
        b[7] = (unsigned char)arg;
        link_send(WL_STA_LEFT, b, 8);
    }
}

static void ap_log(void* ctx, const char* text)
{
    (void)ctx;
    say("wifi: %s", text);
}

static void ap_random(void* ctx, unsigned char* out, unsigned n)
{
    (void)ctx;
    random_bytes(out, n);
}

static long long ap_now(void* ctx)
{
    (void)ctx;
    return ms_now();
}

/* the beacon into the chip (again after a TIM change); 0 = ok, -1 = failed */
static int push_beacon(void)
{
    unsigned char b[512];
    unsigned n;
    pthread_mutex_lock(&g_ap_m);
    n = ap_beacon(&g_ap, b, sizeof(b));
    g_beacon_dirty = 0;
    pthread_mutex_unlock(&g_ap_m);
    if (n && (g_rtw88 ? g_drv->beacon(b, n)
                      : rtwn_r21au_beacon(&g_sc, b, (int)n, g_chan.ic_flags & IEEE80211_CHAN_5GHZ ? 1 : 0))) {
        say("wifi: the beacon could not be put into the chip");
        g_beacon_dirty = 1;   /* again in 200 ms (run) */
        return -1;
    }
    return 0;
}

/* ---- threads: received frames; nbt-carplay's socket ---- */

static volatile int g_rx_run;
static unsigned long long g_rx_transfers, g_rx_frames, g_rx_c2h;

static void rx_frame(const unsigned char* f, unsigned n)
{
    ++g_rx_frames;
    pthread_mutex_lock(&g_ap_m);
    ap_rx(&g_ap, f, n);
    pthread_mutex_unlock(&g_ap_m);
}

static void* rx_thread(void* arg)
{
    static unsigned char b[24 * 512];
    (void)arg;
    before_others(20);
    while (g_rx_run && !g_sc.gone && !wusb_gone(g_usb) && !wusb_wedged(g_usb)) {
        const int n = g_rtw88 ? g_drv->rx(rx_frame) : wusb_in(g_usb, b, sizeof(b), 500);
        int at = 0;
        if (n < 0)
            break;
        if (!n)
            continue;
        ++g_rx_transfers;
        while (!g_rtw88 && at < n) {
            int used = 0, flen = 0, rssi = 0, c2h = 0;
            const uint8_t* f = rtwn_r21au_rx_next(&g_sc, b + at, n - at, &used, &flen, &rssi, &c2h);
            if (c2h)
                ++g_rx_c2h;
            if (f)
                rx_frame(f, (unsigned)flen);
            if (used <= 0)
                break;
            at += used;
        }
    }
    return 0;
}

static void* link_thread(void* arg)
{
    int ls;
    (void)arg;
    while ((ls = loop_listen(g_port)) < 0) {
        static int said;
        if (!said++)
            say("link: 127.0.0.1:%u could not be opened: %s: again every 5 s, no CarPlay until then", g_port, strerror(errno));
        sleep(5);
    }
    say("link: waiting for nbt-carplay on 127.0.0.1:%u", g_port);
    before_others(19);
    while (!g_stop) {
        static struct wl_reader r;
        unsigned char buf[4096];
        int c = accept(ls, 0, 0), hello = 0;
        if (c < 0) {
            if (errno != EINTR)
                usleep(200000);
            continue;
        }
        {   /* the hello first */
            unsigned char h[64];
            const unsigned k = wl_put(h, sizeof(h), WL_HELLO, WIFI_LINK_HELLO, (unsigned)strlen(WIFI_LINK_HELLO));
            if (send(c, h, k, 0) != (ssize_t)k) {
                close(c);
                continue;
            }
        }
        loop_tune(c);
        socket_room(c, SO_SNDBUF);
        socket_room(c, SO_RCVBUF);
        pthread_mutex_lock(&g_link_m);
        g_client = c;
        g_lq_n = 0;
        pthread_mutex_unlock(&g_link_m);
        say("link: nbt-carplay connected");
        link_up_send();
        {
            unsigned char mac[6], lease[10];
            int joined, leased;
            pthread_mutex_lock(&g_link_m);
            joined = g_sta_joined;
            if (joined)
                memcpy(mac, g_sta_mac, 6);
            leased = g_lease_valid;
            if (leased)
                memcpy(lease, g_lease, 10);
            pthread_mutex_unlock(&g_link_m);
            if (joined)
                link_send(WL_STA_JOINED, mac, 6);
            if (leased)
                link_send(WL_LEASE, lease, 10);
        }
        wl_init(&r);
        for (;;) {
            const ssize_t n = recv(c, buf, sizeof(buf), 0);
            unsigned at = 0, type, len;
            const unsigned char* p;
            int got;
            if (n <= 0)
                break;
            while (at < (unsigned)n) {
                at += wl_feed(&r, buf + at, (unsigned)n - at);
                while ((got = wl_next(&r, &type, &p, &len)) == 1) {
                    if (!hello) {
                        if (type != WL_HELLO || len != strlen(WIFI_LINK_HELLO) || memcmp(p, WIFI_LINK_HELLO, len)) {
                            say("link: not nbt-carplay's hello: dropped");
                            got = -1;
                            break;
                        }
                        hello = 1;
                    } else if (type == WL_FRAME_TO_AIR && g_up_valid) {
                        pthread_mutex_lock(&g_ap_m);
                        ap_from_stack(&g_ap, p, len);
                        pthread_mutex_unlock(&g_ap_m);
                    }
                }
                if (got < 0)
                    break;
            }
            if (got < 0)
                break;
        }
        pthread_mutex_lock(&g_link_m);
        g_client = -1;
        g_lq_n = 0;
        pthread_mutex_unlock(&g_link_m);
        shutdown(c, SHUT_RDWR);   /* a send in link_writer() ends */
        pthread_mutex_lock(&g_send_m);
        close(c);
        pthread_mutex_unlock(&g_send_m);
        say("link: nbt-carplay went");
    }
    close(ls);
    return 0;
}

/* ---- the firmware, the passphrase ---- */

/* n bytes of the firmware k, read from where (0: they could not be read): the same bytes if they are the right ones, else 0 */
static unsigned char* fw_checked(unsigned char* b, long n, int k, const char* where, unsigned* size)
{
    unsigned char hash[32];
    char hex[65];
    unsigned i;
    if (!b) {
        say("wifi: firmware %s (%s) could not be read", FIRMWARE[k].file, where);
        return 0;
    }
    mbedtls_sha256(b, (size_t)n, hash, 0);
    for (i = 0; i < 32; ++i)
        sprintf(hex + 2 * i, "%02x", hash[i]);
    if ((unsigned)n != FIRMWARE[k].size || strcmp(hex, FIRMWARE[k].sha256)) {
        say("wifi: firmware %s (%s): %ld bytes, SHA-256 %s; expected %u bytes, %s", FIRMWARE[k].file, where, n, hex,
            FIRMWARE[k].size, FIRMWARE[k].sha256);
        free(b);
        return 0;
    }
    say("wifi: firmware %s (%s, %ld bytes, SHA-256 ok)", FIRMWARE[k].file, where, n);
    *size = (unsigned)n;
    return b;
}

/* n bytes from off; n < 0: the whole file. *got: how many */
static unsigned char* fw_read(FILE* f, long off, long n, long* got)
{
    unsigned char* b;
    if (n < 0) {
        fseek(f, 0, SEEK_END);
        n = ftell(f);
    }
    *got = n;
    b = n > 0 && !fseek(f, off, SEEK_SET) ? (unsigned char*)malloc((size_t)n) : 0;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = 0;
    }
    return b;
}

/* firmware file k (FIRMWARE[]): the file at path; else its part of FIRMWARE_PACK in the folder wifi in g_dir, where the packed
 * ones follow each other in the table's order (firmware/make_pack.py); else a file of its own there: up to 1.7 beta all were,
 * and the Wi-Fi 6 and 7 ones still are */
static unsigned char* load_firmware(const char* path, int k, unsigned* size)
{
    char name[160];
    unsigned char* b;
    FILE* f;
    long n, off = 0;
    int i;
    if (!path && FIRMWARE[k].packed) {
        snprintf(name, sizeof(name), "%s/wifi/" FIRMWARE_PACK, g_dir);
        if ((f = fopen(name, "rb")) != 0) {
            for (i = 0; i < k; ++i)
                off += FIRMWARE[i].packed ? (long)FIRMWARE[i].size : 0;
            b = fw_read(f, off, (long)FIRMWARE[k].size, &n);
            fclose(f);
            if ((b = fw_checked(b, n, k, FIRMWARE_PACK, size)) != 0)
                return b;
        }
    }
    if (!path) {
        snprintf(name, sizeof(name), "%s/wifi/%s", g_dir, FIRMWARE[k].file);
        path = name;
    }
    f = fopen(path, "rb");
    if (!f) {
        if (!FIRMWARE[k].packed)   /* the Wi-Fi 6 and 7 ones, 10 MB together, are not in the package */
            say("wifi: this stick needs the firmware file %s (%s), which is not in our package: see INSTALL.md", path, FIRMWARE[k].name);
        else
            say("wifi: firmware %s missing: install Android Auto again", FIRMWARE[k].file);
        return 0;
    }
    b = fw_read(f, 0, -1, &n);
    fclose(f);
    return fw_checked(b, n, k, path, size);
}

static int make_passphrase(char* out, unsigned size)
{
    static const char set[] = "abcdefghijkmnpqrstuvwxyz23456789";
    unsigned char r[16];
    char name[200], tmp[300], line[24];
    int fd, ok;
    unsigned i;
    if (size < 17)
        return -1;
    if (random_bytes(r, 16)) {   /* it would be kept for good */
        say("wifi: no passphrase is made without real random numbers");
        return -1;
    }
    for (i = 0; i < 16; ++i)
        out[i] = set[r[i] % (sizeof(set) - 1)];
    out[16] = 0;
    snprintf(name, sizeof(name), "%s/%s", g_dir, WIFI_PSK_NAME);
    snprintf(tmp, sizeof(tmp), "%s.tmp", name);
    unlink(tmp);
    i = (unsigned)snprintf(line, sizeof(line), "%s\n", out);
    fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    ok = fd >= 0 && write(fd, line, i) == (int)i;
    if (fd >= 0 && close(fd))
        ok = 0;
    if (!ok || rename(tmp, name)) {
        unlink(tmp);
        say("wifi: %s could not be written: the passphrase lasts only this run", name);
        return 0;
    }
    say("wifi: a passphrase was made (kept in %s; the phones get it over Bluetooth)", name);
    return 0;
}

/* ---- one access point run: the stick from plugged in to gone ---- */

static void stopped(int s)
{
    (void)s;
    g_stop = 1;
    wusb_stopping();
}

static int run(const struct wifi_conf* conf, const struct wifi_fw* fw, unsigned nfw, const struct wusb_id* id,
               int* need_exit)
{
    struct ap_cfg cfg;
    struct ap_io io;
    struct wifi_health health;
    pthread_t rx;
    char m[18];
    unsigned char mac[6];
    int rc, left = 0;
    /* the configured one is 36 unless wifi.conf says otherwise: not for a 2.4 GHz stick */
    const unsigned channel = id->rtw88 == WIFI_CHIP_R88EU && conf->channel > 14 ? CHANNEL_24 : conf->channel;
    long long next_stats = ms_now() + 30000, next_tick = 0, next_beacon = 0, next_probe = ms_now() + 15000;
    memset(&g_sc, 0, sizeof(g_sc));
    memset(&health, 0, sizeof(health));
    *need_exit = 0;
    g_beacon_dirty = 0;
    g_rx_transfers = g_rx_frames = g_rx_c2h = 0;
    g_rtw88 = id->rtw88;
    g_drv = drv_of(id->rtw88);
    if (g_rtw88 && !g_drv) {
        say("wifi: %s: its driver family is not in this build of nbt-wifi", id->name);
        return -1;
    }
    g_usb = wusb_open();
    if (!g_usb)
        return -1;
    memset(&g_chan, 0, sizeof(g_chan));
    g_chan.ic_ieee = (uint8_t)channel;
    g_chan.ic_flags = channel > 14 ? IEEE80211_CHAN_5GHZ : IEEE80211_CHAN_2GHZ;
    g_chan.ic_freq = (uint16_t)(channel > 14 ? 5000 + 5 * channel : 2407 + 5 * channel);
    if (g_rtw88) {
        rc = g_drv->start(g_usb, id->rtw88, fw, nfw, channel, conf->country, mac);
        if (rc) {
            say("wifi: the chip's start failed (%d)", rc);
            goto out;
        }
    } else {
        g_sc.usb = g_usb;
        g_sc.fw_data = fw[0].data;
        g_sc.fw_size = fw[0].size;
        g_sc.ntx = (int)wusb_nout(g_usb);
        rc = rtwn_r21au_attach(&g_sc);
        if (rc) {
            say("wifi: the chip did not answer (%d)", rc);
            goto out;
        }
        memcpy(mac, g_sc.sc_ic.ic_macaddr, 6);
        rc = rtwn_r21au_init(&g_sc, &g_chan);
        if (rc) {
            say("wifi: the chip's start failed (%d)", rc);
            goto out;
        }
        say("wifi: firmware V%u downloaded and ready", (unsigned)g_sc.fwver);
    }
    say("wifi %04x:%04x %s, MAC %s, %u bulk-out pipes", id->vendor, id->product, id->name, mac_text(mac, m),
        wusb_nout(g_usb));
    say("wifi: radio on, channel %u (%u MHz) set; receiving", channel, (unsigned)g_chan.ic_freq);
    memset(&cfg, 0, sizeof(cfg));
    snprintf(cfg.ssid, sizeof(cfg.ssid), "%s", conf->ssid);
    snprintf(cfg.passphrase, sizeof(cfg.passphrase), "%s", conf->passphrase);
    snprintf(cfg.country, sizeof(cfg.country), "%s", conf->country);
    cfg.channel = channel;
    memcpy(cfg.bssid, mac, 6);
    cfg.beacon_tu = 100;
    if (g_rtw88) {   /* the chips of wifi_ids.h with one stream (RTL8821CU, RTL8851BU, MT7610U, RTL8188EUS): MCS 0..7 only */
        cfg.ht_2ss = id->rtw88 != 2 && id->rtw88 != WIFI_CHIP_RTW89 && id->rtw88 != WIFI_CHIP_MT76 && id->rtw88 != WIFI_CHIP_R88EU;
        if (channel == 36)
            cfg.ht_40 = 1;
    }
    memset(&io, 0, sizeof(io));
    io.send = ap_send;
    io.to_stack = ap_to_stack;
    io.event = ap_event;
    io.log = ap_log;
    io.random = ap_random;
    io.now_ms = ap_now;
    pthread_mutex_lock(&g_ap_m);
    rc = ap_init(&g_ap, &cfg, &io);
    pthread_mutex_unlock(&g_ap_m);
    if (rc) {
        say("wifi: the WPA2 key could not be made");
        goto out;
    }
    dhcp_init(&g_dhcp, cfg.bssid, (const unsigned char*)"\xc0\xa8\x69\x01", (const unsigned char*)"\xff\xff\xff\x00",
              10, 99, 3600);
    rc = g_rtw88 ? 0 : rtwn_r21au_run_ap(&g_sc, cfg.bssid, 100);   /* rtw88's: with the first beacon */
    if (rc) {
        say("wifi: access point mode could not be set (%d)", rc);
        goto out;
    }
    if (push_beacon()) {
        say("wifi: initial beacon failed: resetting");
        health.beacon_wedged = 1;
        rc = -1;
        goto out;
    }
    g_rx_run = 1;
    if (pthread_create(&rx, 0, rx_thread, 0)) {
        g_rx_run = 0;
        rc = -1;
        goto out;
    }
    say("wifi: access point up on channel %u, BSSID %s, WPA2-PSK (CCMP)", cfg.channel, mac_end(cfg.bssid, m));
    pthread_mutex_lock(&g_link_m);   /* link_thread() reads it, maybe on another processor core */
    memset(&g_up, 0, sizeof(g_up));
    g_up.channel = cfg.channel;
    memcpy(g_up.bssid, cfg.bssid, 6);
    g_up.security = 2;
    snprintf(g_up.ssid, sizeof(g_up.ssid), "%s", cfg.ssid);
    snprintf(g_up.passphrase, sizeof(g_up.passphrase), "%s", cfg.passphrase);
    memcpy(g_up.ip, "\xc0\xa8\x69\x01", 4);
    memcpy(g_up.netmask, "\xff\xff\xff\x00", 4);
    g_up_valid = 1;
    pthread_mutex_unlock(&g_link_m);
    relay_up(g_up.bssid, g_up.ip, g_up.netmask);
    link_up_send();
    ap_file(1);   /* last: from now on the phones are sent here */
    while (!g_stop && !g_sc.gone && !wusb_gone(g_usb) && !wusb_wedged(g_usb)) {
        const long long t = ms_now();
        if (t >= next_tick) {
            next_tick = t + 100;
            pthread_mutex_lock(&g_ap_m);
            ap_tick(&g_ap);
            pthread_mutex_unlock(&g_ap_m);
        }
        if (t >= next_probe) {   /* a stick that hangs says nothing, as one with no phone near: the beacon is given to it again */
            next_probe = t + 15000;
            if (!g_ap.sta.state)
                g_beacon_dirty = 1;
        }
        if (g_beacon_dirty && t >= next_beacon) {
            if (wifi_health_beacon(&health, push_beacon() == 0)) {
                say("wifi: beacon push failed %u times in a row: resetting", health.beacon_fails);
                break;
            }
            next_beacon = health.beacon_fails ? t + 200 : 0;
        }
        if (t >= next_stats) {
            unsigned most, dropped;
            next_stats = t + 30000;
            log_again();
            pthread_mutex_lock(&g_link_m);
            most = g_lq_most;
            dropped = g_lq_dropped;
            g_lq_most = g_lq_dropped = 0;
            pthread_mutex_unlock(&g_link_m);
            say("wifi: %llu transfers in, %llu frames, %llu reports; station %s; to the phone's program in these 30 s: %u KB "
                "waited at most, %u dropped", g_rx_transfers, g_rx_frames, g_rx_c2h,
                g_ap.sta.state == 3 ? "connected" : g_ap.sta.state ? "joining" : "none", (most + 1023) / 1024, dropped);
        }
        usleep(20000);
    }
    health.unplugged = g_sc.gone || wusb_gone(g_usb);
    health.usb_wedged = wusb_wedged(g_usb);
    g_up_valid = 0;
    pthread_mutex_lock(&g_link_m);
    g_sta_joined = 0;
    g_lease_valid = 0;
    pthread_mutex_unlock(&g_link_m);
    ap_file(0);
    relay_down();
    {
        const unsigned char reason = (unsigned char)(g_stop ? WL_DOWN_STOP
                                                            : (health.usb_wedged || health.beacon_wedged)
                                                                  ? WL_DOWN_ERROR
                                                                  : WL_DOWN_UNPLUGGED);
        pthread_mutex_lock(&g_ap_m);
        if (g_stop || (health.beacon_wedged && !health.unplugged && !health.usb_wedged))
            ap_deauth(&g_ap, 3);   /* leaving */
        else if (g_ap.sta.state) {
            unsigned char b[8];
            memcpy(b, g_ap.sta.mac, 6);
            b[6] = 0;
            b[7] = 1;
            link_send(WL_STA_LEFT, b, 8);
            memset(&g_ap.sta, 0, sizeof(g_ap.sta));
        }
        pthread_mutex_unlock(&g_ap_m);
        link_send(WL_LINK_DOWN, &reason, 1);
    }
    say("wifi: access point down (%s)", g_stop ? "stopping"
                                               : health.usb_wedged    ? "USB transfer wedged"
                                               : health.beacon_wedged ? "beacon queue wedged"
                                                                      : "the stick is gone");
    g_rx_run = 0;
    pthread_join(rx, 0);
    rc = (health.usb_wedged || health.beacon_wedged) ? -1 : 0;
out:
    if (g_rtw88)
        g_drv->stop();
    else {
        rtwn_r21au_stop(&g_sc);
        free(g_sc.sc_priv);
        g_sc.sc_priv = 0;
    }
    left = wusb_close(g_usb);
    g_usb = 0;
    *need_exit = wifi_health_need_exit(&health, left);
    return rc;
}

static int usage(void)
{
    fprintf(stderr, "usage: nbt-wifi [--dir FOLDER] [--conf FILE] [--firmware FILE] [--port N] [--aa-port N] | --probe | --ids\n");
    return 2;
}

/* The Linux drivers read numbers of 2 and 4 bytes at addresses that are no multiple of that, as they may on every ARM that
 * runs Linux. Does this unit let them? If not, the system is asked to do it for this thread and those it starts (slow, but it
 * works). One line for the log; a fault would end the program at the first received frame. */
static sigjmp_buf g_fault;
static void faulted(int s)
{
    siglongjmp(g_fault, s);
}
#ifdef __SANITIZE_ADDRESS__   /* PC tests: here it is meant */
__attribute__((no_sanitize("undefined")))
#endif
static int unaligned(void)   /* 0 = works, 1 = a fault, 2 = wrong values */
{
    static unsigned char b[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    volatile unsigned char* p = b;
    if (sigsetjmp(g_fault, 1))
        return 1;
    return *(volatile unsigned short*)(p + 1) != 0x0201 || *(volatile unsigned*)(p + 1) != 0x04030201u ||
                   *(volatile unsigned*)(p + 2) != 0x05040302u ? 2 : 0;
}
static void check_unaligned(void)
{
    static const char* const R[] = {"allowed", "NOT ALLOWED: only sticks of wifi_ids.h's chips 0 and 14 can work", "WRONG VALUES"};
    struct sigaction a, old;
    int r, asked = 0;
    memset(&a, 0, sizeof(a));
    a.sa_handler = faulted;
    sigaction(SIGBUS, &a, &old);
    r = unaligned();
#ifdef __QNX__
    if (r) {
        int emulate = -1;
        asked = ThreadCtl(_NTO_TCTL_ALIGN_FAULT, &emulate) != -1;
        r = unaligned();
    }
#endif
    sigaction(SIGBUS, &old, 0);
    say("wifi: reading numbers at odd addresses: %s%s", R[r], asked ? " (the system was asked to help)" : "");
}

int main(int argc, char** argv)
{
    const char* conf_path = 0;
    const char* fw_path = 0;
    char conf_name[200], psk_name[200];
    struct wifi_conf conf;
    char err[200];
    struct wifi_fw fw[WIFI_CHIPS][2];
    unsigned nfw[WIFI_CHIPS] = {0};
    int i, probe = 0, waiting_said = 0, exit_code = 0;
    unsigned aa_port = RELAY_PORT;
    long long seen = 0;   /* when the stick was found */
    pthread_t lt, lw;
    setvbuf(stdout, 0, _IOLBF, 0);
    for (i = 0; WIFI_STICKS[i].vendor; ++i) {
        WUSB_IDS[i].vendor = WIFI_STICKS[i].vendor;
        WUSB_IDS[i].product = WIFI_STICKS[i].product;
        WUSB_IDS[i].name = WIFI_STICKS[i].name;
        WUSB_IDS[i].rtw88 = WIFI_STICKS[i].chip;
    }
    for (i = 1; i < argc; ++i) {
        const char* v = i + 1 < argc ? argv[i + 1] : 0;
        if (!strcmp(argv[i], "--conf") && v) {
            conf_path = v;
            ++i;
        } else if (!strcmp(argv[i], "--firmware") && v) {
            fw_path = v;
            ++i;
        } else if (!strcmp(argv[i], "--dir") && v) {
            g_dir = v;
            ++i;
        } else if (!strcmp(argv[i], "--port") && v) {
            g_port = (unsigned)atoi(v);
            ++i;
        } else if (!strcmp(argv[i], "--aa-port") && v) {
            aa_port = (unsigned)atoi(v);
            ++i;
        } else if (!strcmp(argv[i], "--ids")) {
            for (i = 0; WUSB_IDS[i].vendor; ++i)
                printf("%04x:%04x %s\n", WUSB_IDS[i].vendor, WUSB_IDS[i].product, WUSB_IDS[i].name);
            return 0;
        } else if (!strcmp(argv[i], "--probe"))
            probe = 1;
        else
            return usage();
    }
    signal(SIGTERM, stopped);
    signal(SIGINT, stopped);
    signal(SIGPIPE, SIG_IGN);
    if (probe) {
        const struct wusb_id* id;
        if (wusb_start())
            return 1;
        sleep(2);
        id = wusb_present();
        if (id)
            printf("%04x:%04x %s (chip %d)\n", id->vendor, id->product, id->name, id->rtw88);
        else
            printf("no stick\n");
        wusb_stop();
        return id ? 0 : 1;
    }
    unlink(WIFI_AP_FILE);   /* a killed run's */
    if (!conf_path) {
        snprintf(conf_name, sizeof(conf_name), "%s/%s", g_dir, WIFI_CONF_NAME);
        conf_path = conf_name;
    }
    snprintf(psk_name, sizeof(psk_name), "%s/%s", g_dir, WIFI_PSK_NAME);
    if (wifi_conf_load(conf_path, psk_name, &conf, err, sizeof(err))) {
        say("wifi: %s: %s", conf_path, err);
        return 1;
    }
    check_unaligned();
    if (!conf.passphrase[0] && make_passphrase(conf.passphrase, sizeof(conf.passphrase)))
        return 1;
    if (!conf.ssid[0]) {
        unsigned char bt[6], h[32];
        char text[256];
        size_t n = 0;
        FILE* f = fopen("/var/opt/conn/bdaddr.txt", "r");
        if (!f)
            f = fopen(BDADDR, "r");
        if (f) {
            n = fread(text, 1, sizeof(text) - 1, f);
            fclose(f);
        }
        text[n] = 0;
        if (hex12(text, bt)) {   /* no such file: of the password, which stays too */
            mbedtls_sha256((const unsigned char*)conf.passphrase, strlen(conf.passphrase), h, 0);
            memcpy(bt, h, 6);
        }
        wifi_ssid_auto(&conf, (unsigned)bt[4] << 8 | bt[5]);
    }
    say("wifi: channel %u, country %s (%s)", conf.channel, conf.country, conf_path);
    if (relay_start(RELAY_PORT, aa_port, relay_to_air))
        say("relay: could not start: no Android Auto over this stick");
    if (pthread_create(&lw, 0, link_writer, 0) || pthread_create(&lt, 0, link_thread, 0))
        return 1;
    if (wusb_start())
        return 1;
    while (!g_stop) {
        const struct wusb_id* id = wusb_present();
        log_again();
        if (!id) {
            seen = 0;
            if (!waiting_said) {
                say("wifi: waiting for a stick (%u known USB IDs, wifi_ids.h)", (unsigned)(sizeof(WIFI_STICKS) / sizeof(WIFI_STICKS[0]) - 1));
                waiting_said = 1;
            }
            usleep(500000);
            continue;
        }
        waiting_said = 0;
        if (id->rtw88 == WIFI_CHIP_CD) {   /* before BMW's drive program has it, so at once; the stick is then found anew */
            const int rc = wusb_eject();
            say("wifi: the stick shows itself as a CD with its driver: %s", rc ? "not switched, again in 5 s" : "ejected, it comes back as a Wi-Fi stick");
            seen = 0;
            for (i = 0; i < (rc ? 25 : 10) && !g_stop; ++i)
                usleep(200000);
            continue;
        }
        if (!seen) {
            seen = ms_now();
            if (id->rtw88)
                say("wifi: %s found, started in %d s (after BMW's media launcher has reset it)", id->name, (int)((LAUNCHER_MS + 999) / 1000));
        }
        if (!nfw[id->rtw88]) {   /* the chip's files: fw_path (--firmware) stands for its first */
            unsigned k;
            for (k = 0; k < sizeof(FIRMWARE) / sizeof(FIRMWARE[0]); ++k)
                if (FIRMWARE[k].chip == id->rtw88 && nfw[id->rtw88] < 2) {
                    struct wifi_fw* w = &fw[id->rtw88][nfw[id->rtw88]];
                    w->name = FIRMWARE[k].name;
                    if (!(w->data = load_firmware(nfw[id->rtw88] ? 0 : fw_path, (int)k, &w->size))) {
                        while (nfw[id->rtw88])
                            free((void*)fw[id->rtw88][--nfw[id->rtw88]].data);
                        break;
                    }
                    ++nfw[id->rtw88];
                }
            if (!nfw[id->rtw88]) {   /* nothing to be done until another stick, or the file, is there */
                say("wifi: this stick is left alone until it is plugged in again");
                while (!g_stop && wusb_present() == id)
                    usleep(500000);
                continue;
            }
        }
        if (id->rtw88 && ms_now() - seen < LAUNCHER_MS) {
            usleep(100000);
            continue;
        }
        {
            int need_exit = 0;
            const int rrc = run(&conf, fw[id->rtw88], nfw[id->rtw88], id, &need_exit);
            if (need_exit && !g_stop) {
                say("wifi: exiting so the USB stack starts fresh on the next run");
                exit_code = 1;
                break;
            }
            if (rrc && !g_stop)
                sleep(3);   /* a failed start: again in a moment (the stick may still be settling) */
            else if (!g_stop)
                sleep(1);
        }
    }
    link_flush();
    wusb_stop();
    unlink(WIFI_AP_FILE);
    say("wifi: stopped");
    return exit_code;
}
