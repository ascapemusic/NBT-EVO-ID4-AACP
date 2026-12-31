/* Written for this project (2026-12-21) on the model of valinet/nbt-aacp's rtw88_glue.c (ghreyy59) */
/* nbt_wifi: Linux 7.4's rtw89 (unchanged) on nbt_wifi's stick and access point (wifi_drv.h): what rtw89's files call
 * outside themselves (kcompat.h: USB, mac80211, work, time), and mac80211's part, for one access point and one station.
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause (as rtw89)
 *
 * One lock (g_m) around every entry into rtw89. Its works run in order when due, at the end of each entry (rx() comes
 * at least every 500 ms). USB: a bulk-out urb completes before usb_submit_urb() returns; the bulk-in urbs wait in order
 * for rx(), which reads the stick without g_m so that tx() is never held up by a read. While rtw89 waits for an answer
 * of the firmware (wait_for_completion_timeout, under g_m) rtw89_wait_done() reads the stick itself: the answer comes
 * in a received transfer. Reads are one at a time (g_in_m, never held while taking g_m); the urb lists have their own
 * short lock (g_q_m). Received frames go to nbt_wifi once g_m is let go, so that its answers can come straight back in
 * through tx().
 */
#include <pthread.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include <core.h>   /* rtw89's headers as system headers (build-rtw89.sh: -isystem): their warnings are rtw89's */
#include <mac.h>
#include <usb.h>
#include "../wifi_ap.h"
#include "../wifi_drv.h"
#include "../wifi_usb.h"

/* the chips' usb_driver (rtw8851bu.c, rtw8852au.c, rtw8852bu.c, rtw8852cu.c; kcompat.h's module_usb_driver()) */
const struct usb_driver* rtw89_usb_driver_rtw_8851bu_driver(void);
const struct usb_driver* rtw89_usb_driver_rtw_8852au_driver(void);
const struct usb_driver* rtw89_usb_driver_rtw_8852bu_driver(void);
const struct usb_driver* rtw89_usb_driver_rtw_8852cu_driver(void);

#define NWQ 8

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;     /* rtw89 */
static pthread_mutex_t g_in_m = PTHREAD_MUTEX_INITIALIZER;  /* one bulk-in read at a time */
static pthread_mutex_t g_q_m = PTHREAD_MUTEX_INITIALIZER;   /* g.in, g.done */
static struct {
    struct wusb* u;
    const struct wifi_fw* fw;
    unsigned nfw;
    volatile int gone;
    int ap;
    enum nl80211_band band;
    struct usb_device udev;
    struct usb_host_endpoint ep[RTW89_MAX_ENDPOINT_NUM];
    struct usb_host_interface alt;
    struct usb_interface intf;
    u8 out_ep[RTW89_MAX_BULKOUT_NUM];   /* the endpoint number of each wusb bulk-out pipe */
    unsigned nout;
    const struct usb_driver* drv;
    struct ieee80211_hw* hw;
    const struct ieee80211_ops* ops;   /* rtw89's copy of rtw89_ops (chanctx or not: the firmware decides) */
    struct ieee80211_vif* vif;
    struct ieee80211_chanctx_conf* ctx;
    int ctx_added, ctx_assigned;
    struct ieee80211_sta* sta;
    struct urb* in;     /* bulk-in urbs submitted, oldest first (g_q_m) */
    struct urb* done;   /* read, waiting for their completion under g_m, oldest first (g_q_m) */
    struct work_struct* works;   /* queued, oldest first */
    struct workqueue_struct wq[NWQ];
    unsigned nwq;
    struct sk_buff_head rx;   /* frames for nbt_wifi */
    u8 beacon[512];
    unsigned beacon_n;
    char hint[2];   /* regulatory_hint()'s country, for start() */
    u8 peer[ETH_ALEN];   /* the last (re)association request's station, and its rates */
    u32 peer_rates;
} g;

/* ---- time, bits, log ---- */

long long rtw88_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

long long rtw89_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

void rtw88_udelay(unsigned us)
{
    if (us < 1000)
        wusb_spin_us(us);
    else
        usleep(us);
}

void rtw88_msleep(unsigned ms)
{
    usleep(ms * 1000);
}

unsigned long rtw88_find_bit(const unsigned long* a, unsigned long n, unsigned long from, int set)
{
    while (from < n && test_bit((int)from, a) != set)
        ++from;
    return from < n ? from : n;
}

void rtw88_log(const char* fmt, ...)   /* as nbt_wifi's say(): one line, time first */
{
    struct timespec ts;
    char b[256];
    size_t n;
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    n = strlen(b);
    while (n && b[n - 1] == '\n')
        b[--n] = 0;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    printf("%5ld.%03ld rtw89: %s\n", (long)ts.tv_sec % 100000, ts.tv_nsec / 1000000, b);
}

/* lib/sort.c's, as an insertion sort (rtw89 sorts a handful of beacon drift samples) */
void sort(void* base, size_t num, size_t size, int (*cmp)(const void*, const void*), void (*swp)(void*, void*, int))
{
    char* b = (char*)base;
    char t[64];
    size_t i, j;
    (void)swp;
    if (size > sizeof(t))
        return;
    for (i = 1; i < num; ++i)
        for (j = i; j > 0 && cmp(b + (j - 1) * size, b + j * size) > 0; --j) {
            memcpy(t, b + j * size, size);
            memcpy(b + j * size, b + (j - 1) * size, size);
            memcpy(b + (j - 1) * size, t, size);
        }
}

/* ---- work ---- */

struct workqueue_struct* rtw89_alloc_wq(const char* name)
{
    struct workqueue_struct* q;
    if (g.nwq >= NWQ)
        return 0;
    q = &g.wq[g.nwq++];
    q->rx = strstr(name, "rx") != 0;   /* usb.c's "rtw89_usb: rx wq" */
    return q;
}

void rtw88_queue_work(struct work_struct* w, unsigned long delay_ms)
{
    struct work_struct** p = &g.works;
    if (w->pending)   /* queue_work(), queue_delayed_work(): a queued work stays as it is */
        return;
    while (*p)
        p = &(*p)->next;
    w->pending = 1;
    w->due = rtw88_ms() + (long long)delay_ms;
    w->next = 0;
    *p = w;
}

bool rtw88_cancel_work(struct work_struct* w)
{
    struct work_struct** p;
    for (p = &g.works; *p; p = &(*p)->next)
        if (*p == w) {
            *p = w->next;
            w->pending = 0;
            return 1;
        }
    return 0;
}

void rtw89_wiphy_work_run(struct work_struct* w)
{
    struct wiphy_work* ww = container_of(w, struct wiphy_work, work);
    ww->func(g.hw->wiphy, ww);
}

/* the works due, oldest first; rx_only: those of usb.c's rx queue alone (as Linux runs them beside a waiting
 * wiphy-locked call) */
static void run_works(int rx_only)
{
    int n;
    for (n = 0; n < 64; ++n) {   /* a work queuing itself again at once waits for the next entry */
        const long long t = rtw88_ms();
        struct work_struct** p = &g.works;
        struct work_struct* w;
        while (*p && ((*p)->due > t || (rx_only && !((*p)->wq && (*p)->wq->rx))))
            p = &(*p)->next;
        if (!(w = *p))
            return;
        *p = w->next;
        w->pending = 0;
        w->func(w);
    }
}

/* ---- firmware, regulatory ---- */

int request_firmware(const struct firmware** fw, const char* name, struct device* dev)
{
    static struct firmware f[4];   /* nbt_wifi read them and checked their size and SHA-256 */
    unsigned i;
    (void)dev;
    for (i = 0; i < g.nfw && i < 4; ++i)
        if (g.fw[i].name && !strcmp(g.fw[i].name, name)) {
            f[i].data = g.fw[i].data;
            f[i].size = g.fw[i].size;
            *fw = &f[i];
            return 0;
        }
    *fw = 0;
    return -ENOENT;   /* rtw89 tries its next file format */
}

static void regd(const char* a, enum nl80211_reg_initiator by)   /* as cfg80211 hands a country to the driver */
{
    struct regulatory_request r;
    memset(&r, 0, sizeof(r));
    r.initiator = by;
    r.alpha2[0] = a[0];
    r.alpha2[1] = a[1];
    if (g.hw->wiphy->reg_notifier)
        g.hw->wiphy->reg_notifier(g.hw->wiphy, &r);
}

/* rtw89_regd_init_hint() in probe: the country in the efuse. cfg80211 hands it to the driver later, from its own work;
 * here once the chip is on (start()) */
int regulatory_hint(struct wiphy* w, const char* alpha2)
{
    (void)w;
    g.hint[0] = alpha2[0];
    g.hint[1] = alpha2[1];
    return 0;
}

/* ---- mac80211 ---- */

struct ieee80211_hw* ieee80211_alloc_hw(size_t priv_len, const struct ieee80211_ops* ops)
{
    struct both {
        struct ieee80211_hw hw;
        struct wiphy wiphy;
    }* b = (struct both*)calloc(1, ALIGN(sizeof(struct both), 16) + priv_len);
    if (!b)
        return 0;
    b->hw.wiphy = &b->wiphy;
    b->hw.priv = (char*)b + ALIGN(sizeof(struct both), 16);
    b->wiphy.hw = &b->hw;
    b->wiphy.rts_threshold = (u32)-1;   /* cfg80211's default (net/wireless/core.c): no RTS */
    g.ops = ops;
    g.hw = &b->hw;   /* for what runs inside probe; start() takes it again from the probe's result */
    return &b->hw;
}

void ieee80211_free_hw(struct ieee80211_hw* hw)
{
    free(hw);
}

static const u8* find_ie(const u8* p, unsigned n, unsigned id)
{
    unsigned at;
    for (at = 0; at + 2 <= n && at + 2 + p[at + 1] <= n; at += 2u + p[at + 1])
        if (p[at] == id)
            return p + at;
    return 0;
}

/* the (Extended) Supported Rates elements as mac80211's bitmap over the band's rates; basic: those marked basic */
static u32 rates(const u8* p, unsigned n, int basic)
{
    const struct ieee80211_supported_band* sb = g.hw->wiphy->bands[g.band];
    unsigned at, k;
    int i;
    u32 r = 0;
    for (at = 0; sb && at + 2 <= n && at + 2 + p[at + 1] <= n; at += 2u + p[at + 1])
        for (k = 0; (p[at] == 1 || p[at] == 50) && k < p[at + 1]; ++k)
            for (i = 0; i < sb->n_bitrates; ++i)
                if (sb->bitrates[i].bitrate == (p[at + 2 + k] & 0x7f) * 5 && (!basic || p[at + 2 + k] & 0x80))
                    r |= 1u << i;
    return r;
}

struct sk_buff* ieee80211_beacon_get_tim(struct ieee80211_hw* hw, struct ieee80211_vif* vif, u16* tim_offset,
                                         u16* tim_length, unsigned link_id)
{
    struct sk_buff* s = g.beacon_n ? dev_alloc_skb(g.beacon_n + 64) : 0;   /* room for a P2P NoA (never here) */
    const u8* tim = g.beacon_n ? find_ie(g.beacon + 36, g.beacon_n - 36, WLAN_EID_TIM) : 0;
    (void)hw, (void)vif, (void)link_id;
    if (s)
        skb_put_data(s, g.beacon, g.beacon_n);
    if (tim_offset)   /* from the frame's start, as mac80211's */
        *tim_offset = tim ? (u16)(tim - g.beacon) : 0;
    if (tim_length)
        *tim_length = tim ? (u16)(tim[1] + 2) : 0;
    return s;
}

struct ieee80211_sta* ieee80211_find_sta(struct ieee80211_vif* vif, const u8* addr)
{
    (void)vif;
    return g.sta && ether_addr_equal(g.sta->addr, addr) ? g.sta : 0;
}

struct ieee80211_sta* rtw89_the_sta(struct ieee80211_hw* hw)
{
    (void)hw;
    return g.sta;
}

void ieee80211_iterate_active_interfaces_atomic(struct ieee80211_hw* hw, u32 flags,
                                                void (*it)(void* data, u8* mac, struct ieee80211_vif* vif),
                                                void* data)
{
    (void)hw, (void)flags;
    if (g.vif)
        it(data, g.vif->addr, g.vif);
}

void ieee80211_iterate_stations_atomic(struct ieee80211_hw* hw, void (*it)(void* data, struct ieee80211_sta* sta),
                                       void* data)
{
    (void)hw;
    if (g.sta)
        it(data, g.sta);
}

int ieee80211_channel_to_frequency(int chan, enum nl80211_band band)
{
    if (band == NL80211_BAND_6GHZ)
        return chan == 2 ? 5935 : 5950 + 5 * chan;
    return band == NL80211_BAND_5GHZ ? 5000 + 5 * chan : chan == 14 ? 2484 : 2407 + 5 * chan;
}

/* cfg80211's: a channel's 20 MHz definition (the only type rtw89 asks for: NL80211_CHAN_NO_HT) */
void cfg80211_chandef_create(struct cfg80211_chan_def* c, struct ieee80211_channel* chan, enum nl80211_channel_type t)
{
    memset(c, 0, sizeof(*c));
    c->chan = chan;
    c->width = t == NL80211_CHAN_NO_HT ? NL80211_CHAN_WIDTH_20_NOHT : NL80211_CHAN_WIDTH_20;
    c->center_freq1 = chan ? chan->center_freq : 0;
}

/* cfg80211's, for legacy, HT and VHT rates at 20/40/80 MHz (100 kbit/s); HE/EHT: none here (rtw89's debugfs only) */
u32 cfg80211_calculate_bitrate(struct rate_info* r)
{
    static const int m[10] = {1, 2, 3, 4, 6, 8, 9, 10, 12, 40 / 3};
    long long b;
    int mcs, nss;
    if (!(r->flags & (RATE_INFO_FLAGS_MCS | RATE_INFO_FLAGS_VHT_MCS)))
        return r->legacy;
    mcs = r->flags & RATE_INFO_FLAGS_MCS ? r->mcs & 7 : r->mcs;
    nss = r->flags & RATE_INFO_FLAGS_MCS ? (r->mcs >> 3) + 1 : r->nss;
    if (mcs > 9 || nss < 1)
        return 0;
    b = (r->bw == RATE_INFO_BW_80 ? 29250000LL : r->bw == RATE_INFO_BW_40 ? 13500000LL : 6500000LL) * m[mcs] * nss;
    if (mcs == 9)   /* 256-QAM 5/6: 40/3 of MCS 0 */
        b = b * 40 / 39;
    if (r->flags & RATE_INFO_FLAGS_SHORT_GI)
        b = b / 9 * 10;
    return (u32)((b + 50000) / 100000);
}

/* a received frame, as mac80211 takes it: to nbt_wifi without its FCS */
void ieee80211_rx_napi(struct ieee80211_hw* hw, struct ieee80211_sta* sta, struct sk_buff* s, struct napi_struct* napi)
{
    const struct ieee80211_rx_status* st = IEEE80211_SKB_RXCB(s);
    const u8* f = s->data;
    (void)hw, (void)sta, (void)napi;
    if (s->len < 4 + 10 || st->flag & (RX_FLAG_FAILED_FCS_CRC | RX_FLAG_NO_PSDU)) {   /* mac80211 drops them too */
        kfree_skb(s);
        return;
    }
    s->len -= 4;   /* the FCS (rtw89: IEEE80211_HW_RX_INCLUDES_FCS) */
    if (s->len >= 28 && (f[0] == 0x00 || f[0] == 0x20)) {   /* (re)association request: rates for sta() */
        const unsigned at = f[0] ? 34 : 28;
        memcpy(g.peer, f + 10, ETH_ALEN);
        g.peer_rates = s->len > at ? rates(f + at, s->len - at, 0) : 0;
    }
    skb_queue_tail(&g.rx, s);
}

/* ---- linux/usb.h over wifi_usb.h ---- */

/* rtw89's register requests (usb.c: 0x05, the address's bits 23..16 in the index). The USB 3 switch
 * (rtw89_usb_switch_mode(): the stick would come back as a new device) is never asked for: the head unit's ports are
 * USB 2, and the 4-byte read of R_AX_PAD_CTRL2 / R_BE_PAD_CTRL2 (both 0xC4) reports MATCH_CNT = USB_SWITCH_DELAY,
 * which rtw89 takes as "tried before, a USB 2 port". Only that read reads 0xC4 (usb.c). */
int usb_control_msg(struct usb_device* d, unsigned pipe, u8 request, u8 type, u16 value, u16 index, void* data, u16 size,
                    int timeout_ms)
{
    static volatile int failed;   /* the request before this one */
    const long long t0 = rtw88_ms();
    int rc;
    (void)d, (void)pipe;
    if (g.gone)
        return -ENODEV;
    if (size == 4 && request == RTW89_USB_VENQT && type == RTW89_USB_VENQT_WRITE && value == R_AX_PAD_CTRL2 && !index)
        return size;   /* the USB 3 switch, after a read that failed: not done */
    rc = wusb_ctrl(g.u, type, request, value, index, data, size, (unsigned)timeout_ms);
    if (rc == -ENXIO) {
        g.gone = 1;
        return -ENODEV;
    }
    if (rc != size) {
        /* after five failures in a row, which take no time when each is an error at once, rtw89 would leave the stick alone for
         * good. Whether it hangs is found out over some seconds, in wifi_usb.c: it is gone then, above */
        if (failed && rtw88_ms() - t0 < 100)   /* one alone does not hold up a stick that works */
            usleep(100000);
        failed = 1;
        if (g.hw)
            atomic_set(&rtw89_usb_priv((struct rtw89_dev*)g.hw->priv)->continual_io_error, 0);
    } else
        failed = 0;
    if (rc == 4 && request == RTW89_USB_VENQT && type == RTW89_USB_VENQT_READ && value == R_AX_PAD_CTRL2 && !index) {
        u32 v = get_unaligned_le32(data);
        v = (v & ~(u32)B_AX_MATCH_CNT) | FIELD_PREP(B_AX_MATCH_CNT, USB_SWITCH_DELAY);
        put_unaligned_le32(v, data);
    }
    return rc;
}

static int out_index(unsigned ep)   /* the wusb bulk-out pipe of an endpoint number */
{
    unsigned i;
    for (i = 0; i < g.nout; ++i)
        if (g.out_ep[i] == ep)
            return (int)i;
    return -1;
}

int usb_submit_urb(struct urb* u, gfp_t f)
{
    int rc, i;
    (void)f;
    if (g.gone)
        return -ENODEV;
    if (u->pipe & USB_DIR_IN) {
        struct urb** p;
        pthread_mutex_lock(&g_q_m);
        for (p = &g.in; *p; p = &(*p)->next)
            ;
        u->next = 0;
        *p = u;
        pthread_mutex_unlock(&g_q_m);
        return 0;
    }
    if ((i = out_index(u->pipe)) < 0)
        return -EINVAL;
    rc = wusb_out(g.u, (unsigned)i, u->transfer_buffer, u->transfer_buffer_length, 1000);
    /* whole bulk packets (512 bytes at high speed): a zero-length one ends the transfer, as a host controller does for
     * URB_ZERO_PACKET */
    if (!rc && u->transfer_flags & URB_ZERO_PACKET && u->transfer_buffer_length && !(u->transfer_buffer_length % 512u))
        rc = wusb_out(g.u, (unsigned)i, u->transfer_buffer, 0, 1000);
    if (rc == ENXIO) {
        g.gone = 1;
        return -ENODEV;
    }
    /* as Linux ends a transfer that was taken back, or not understood: any other error is "unplugged" to rtw89, for good */
    u->status = !rc ? 0 : rc == ETIMEDOUT ? -ECONNRESET : -EPROTO;
    u->actual_length = rc ? 0 : u->transfer_buffer_length;
    (u->complete)(u);
    return 0;
}

static int urb_unlink(struct urb** l, struct urb* u)
{
    for (; *l; l = &(*l)->next)
        if (*l == u) {
            *l = u->next;
            return 1;
        }
    return 0;
}

void usb_kill_urb(struct urb* u)   /* under g_m and g_in_m (stop()): no read is using it */
{
    int found;
    pthread_mutex_lock(&g_q_m);
    found = urb_unlink(&g.in, u) || urb_unlink(&g.done, u);
    pthread_mutex_unlock(&g_q_m);
    if (found) {
        u->status = -ENOENT;
        u->actual_length = 0;
        (u->complete)(u);
    }
}

/* one bulk-in read into the oldest urb (g_in_m held): onto g.done if it brought something, else back first */
static int read_in(unsigned ms)
{
    struct urb* u;
    int n;
    pthread_mutex_lock(&g_q_m);
    if ((u = g.gone ? 0 : g.in) != 0)
        g.in = u->next;
    pthread_mutex_unlock(&g_q_m);
    if (!u)
        return 0;
    n = wusb_in_pipe(g.u, 0, u->transfer_buffer, u->transfer_buffer_length, ms);   /* usb.c reads in_pipe[0] */
    pthread_mutex_lock(&g_q_m);
    if (n > 0) {
        struct urb** p;
        for (p = &g.done; *p; p = &(*p)->next)
            ;
        u->actual_length = (u32)n;
        u->next = 0;
        *p = u;
    } else {
        u->next = g.in;
        g.in = u;
    }
    pthread_mutex_unlock(&g_q_m);
    if (n < 0)
        g.gone = 1;
    return n;
}

/* the urbs read, completed in order (g_m held): rtw89 queues them for its rx work and submits the urbs again */
static void complete_done(void)
{
    for (;;) {
        struct urb* u;
        pthread_mutex_lock(&g_q_m);
        if ((u = g.done) != 0)
            g.done = u->next;
        pthread_mutex_unlock(&g_q_m);
        if (!u)
            return;
        u->status = 0;
        (u->complete)(u);
    }
}

/* wait_for_completion_timeout(): rtw89 waits (g_m held) for a firmware answer, which comes in a received transfer */
unsigned long rtw89_wait_done(struct completion* c, unsigned long timeout_ms)
{
    const long long end = rtw88_ms() + (long long)timeout_ms;
    while (!c->done && !g.gone) {
        pthread_mutex_lock(&g_in_m);   /* waits for rx()'s read, which then lies on g.done */
        complete_done();
        run_works(1);
        if (!c->done && !g.in)
            usleep(1000);   /* every urb taken: rtw89's rx work submits them again */
        else if (!c->done) {
            read_in(10);
            complete_done();
            run_works(1);
        }
        pthread_mutex_unlock(&g_in_m);
        if (rtw88_ms() >= end)
            break;
    }
    return c->done ? 1UL : 0UL;
}

/* ---- nbt_wifi's access point (wifi_drv.h), driven as mac80211 drives it for hostapd ---- */

static int chip_driver(int chip)   /* wifi_ids.h's chip numbers */
{
    switch (chip) {
    case 6: g.drv = rtw89_usb_driver_rtw_8851bu_driver(); return 0;
    case 7: g.drv = rtw89_usb_driver_rtw_8852au_driver(); return 0;
    case 8: g.drv = rtw89_usb_driver_rtw_8852bu_driver(); return 0;
    case 9: g.drv = rtw89_usb_driver_rtw_8852cu_driver(); return 0;
    }
    return -EINVAL;
}

/* mac80211's view of the channel: the band's channel, 40 MHz (36+40, centre 5190 MHz) on channel 36 as nbt_wifi's
 * beacon says (wifi_ap.c: secondary channel above), else 20 MHz */
static int chandef(unsigned channel, struct cfg80211_chan_def* c)
{
    struct ieee80211_supported_band* sb = g.hw->wiphy->bands[g.band];
    int i;
    for (i = 0; sb && i < sb->n_channels && sb->channels[i].hw_value != channel; ++i)
        ;
    if (!sb || i >= sb->n_channels)
        return -EINVAL;
    memset(c, 0, sizeof(*c));
    c->chan = &sb->channels[i];
    c->width = channel == 36 ? NL80211_CHAN_WIDTH_40 : NL80211_CHAN_WIDTH_20;
    c->center_freq1 = sb->channels[i].center_freq + (channel == 36 ? 10 : 0);
    return 0;
}

static void stop_locked(void);

static int start(struct wusb* u, int chip, const struct wifi_fw* fw, unsigned nfw, unsigned channel, const char* country,
                 unsigned char mac[6])
{
    static struct usb_device_id id;   /* driver_info 0: each chip file's own rtw89_driver_info */
    struct rtw89_dev* d = 0;
    struct cfg80211_chan_def cd;
    unsigned i, k = 0, nin = wusb_nin(u);
    int rc;
    pthread_mutex_lock(&g_m);
    memset(&g, 0, sizeof(g));
    skb_queue_head_init(&g.rx);
    g.u = u;
    g.fw = fw;
    g.nfw = nfw;
    g.band = channel > 14 ? NL80211_BAND_5GHZ : NL80211_BAND_2GHZ;
    g.udev.speed = USB_SPEED_HIGH;   /* the head unit's ports are USB 2 */
    /* the endpoints as usb.c parses them: bulk in first (in_pipe[]), then bulk out in descriptor order (out_pipe[],
     * which the chip's bulkout_id table indexes) */
    for (i = 0; i < nin && i < RTW89_MAX_BULKIN_NUM && k < RTW89_MAX_ENDPOINT_NUM; ++i, ++k) {
        g.ep[k].desc.bEndpointAddress = (u8)wusb_ep(u, 1, i);
        g.ep[k].desc.bmAttributes = 2;
    }
    g.nout = wusb_nout(u);
    if (g.nout > RTW89_MAX_BULKOUT_NUM)
        g.nout = RTW89_MAX_BULKOUT_NUM;
    for (i = 0; i < g.nout && k < RTW89_MAX_ENDPOINT_NUM; ++i, ++k) {
        g.ep[k].desc.bEndpointAddress = (u8)(wusb_ep(u, 0, i) & 0x7f);
        g.ep[k].desc.bmAttributes = 2;
        g.out_ep[i] = (u8)(g.ep[k].desc.bEndpointAddress & 0x0f);
    }
    g.alt.desc.bNumEndpoints = (u8)k;
    g.alt.endpoint = g.ep;
    g.intf.altsetting = &g.alt;
    g.intf.udev = &g.udev;
    rc = chip_driver(chip);
    if (!rc)
        rc = g.drv->probe(&g.intf, &id);
    g.hw = rc ? 0 : (struct ieee80211_hw*)usb_get_intfdata(&g.intf);   /* a failed probe freed its hw */
    if (!rc && !g.hw)
        rc = -ENODEV;   /* rtw89 let the stick go (its USB 3 switch) */
    if (!rc) {
        d = (struct rtw89_dev*)g.hw->priv;
        rtw88_log("chip %s, CV %x, RFE %u, firmware %s, %s channel contexts: starting it", d->chip->chip_id == RTL8851B
                  ? "RTL8851B" : d->chip->chip_id == RTL8852A ? "RTL8852A" : d->chip->chip_id == RTL8852B ? "RTL8852B"
                  : "RTL8852C", d->hal.cv, d->efuse.rfe_type, g.hw->wiphy->fw_version,
                  g.ops->assign_vif_chanctx ? "with" : "without");
        rc = g.ops->start(g.hw);
    }
    if (!rc) {   /* the efuse's country, if any, wins (rtw89's regd.c); else the country as "iw reg set" gives it */
        if (g.hint[0])
            regd(g.hint, NL80211_REGDOM_SET_BY_DRIVER);
        regd(country, NL80211_REGDOM_SET_BY_USER);
        g.vif = (struct ieee80211_vif*)calloc(1, sizeof(*g.vif) + (size_t)g.hw->vif_data_size);
        rc = g.vif ? 0 : -ENOMEM;
    }
    if (!rc) {   /* as ieee80211_do_open() for an access point */
        struct ieee80211_vif* v = g.vif;
        v->type = NL80211_IFTYPE_AP;
        memcpy(v->addr, d->efuse.addr, ETH_ALEN);
        v->bss_conf.vif = v;
        v->bss_conf.link_id = 0;
        memcpy(v->bss_conf.addr, v->addr, ETH_ALEN);
        v->bss_conf.bssid = v->addr;
        v->bss_conf.power_type = IEEE80211_REG_UNSET_AP;
        v->link_conf[0] = &v->bss_conf;
        if ((rc = g.ops->add_interface(g.hw, v)) != 0) {
            free(v);
            g.vif = 0;
        } else {   /* mac80211's receive filter for an access point (fif_probe_req, fif_pspoll): frames of stations
                    * not yet added too (rtw89 clears its address-CAM match), so that their authentication comes in */
            unsigned fif = FIF_PSPOLL | FIF_PROBE_REQ;
            g.ops->configure_filter(g.hw, FIF_ALLMULTI | FIF_FCSFAIL | FIF_PLCPFAIL | FIF_BCN_PRBRESP_PROMISC |
                                              FIF_CONTROL | FIF_OTHER_BSS | FIF_PSPOLL | FIF_PROBE_REQ, &fif, 0);
        }
    }
    if (!rc)
        rc = chandef(channel, &cd);
    if (!rc && g.ops->assign_vif_chanctx) {   /* as ieee80211_link_use_channel(): a channel context, the link on it */
        g.ctx = (struct ieee80211_chanctx_conf*)calloc(1, sizeof(*g.ctx) + (size_t)g.hw->chanctx_data_size);
        rc = g.ctx ? 0 : -ENOMEM;
        if (!rc) {
            g.ctx->def = g.ctx->min_def = cd;
            g.ctx->radio_idx = -1;
            g.ctx->rx_chains_static = g.ctx->rx_chains_dynamic = 1;
            g.vif->bss_conf.chanreq.oper = cd;
            rc = g.ops->add_chanctx(g.hw, g.ctx);
            g.ctx_added = !rc;
        }
        if (!rc) {
            rc = g.ops->assign_vif_chanctx(g.hw, g.vif, &g.vif->bss_conf, g.ctx);
            g.ctx_assigned = !rc;
        }
    } else if (!rc) {   /* mac80211's emulation for a driver without channel contexts: hw->conf and config() */
        g.vif->bss_conf.chanreq.oper = cd;
        g.hw->conf.chandef = cd;
        rc = g.ops->config(g.hw, -1, IEEE80211_CONF_CHANGE_CHANNEL);
    }
    if (!rc) {
        memcpy(mac, g.vif->addr, ETH_ALEN);
        rtw88_log("access point %02x:%02x:%02x:%02x:%02x:%02x on channel %u (%u MHz wide), country %.2s, USB 2", mac[0],
                  mac[1], mac[2], mac[3], mac[4], mac[5], channel, cd.width == NL80211_CHAN_WIDTH_40 ? 40u : 20u,
                  country);
    }
    run_works(0);
    if (!rc && g.gone)
        rc = -ENODEV;
    if (rc) {
        rtw88_log("not started (%d)", rc);
        stop_locked();
    }
    pthread_mutex_unlock(&g_m);
    return rc;
}

static int beacon(const unsigned char* b, unsigned n)
{
    /* the access point's own EDCA as hostapd's tx_queue_data0..3 defaults (aifs, cw_min, cw_max, TXOP in 32 us), in
     * mac80211's queue order VO VI BE BK; the beacon's WMM element is the stations' */
    static const u16 edca[4][4] = {{1, 3, 7, 47}, {1, 7, 15, 94}, {3, 15, 63, 0}, {7, 15, 1023, 0}};
    struct ieee80211_bss_conf* bc;
    int rc = -1, i;
    pthread_mutex_lock(&g_m);
    if (g.vif && !g.gone && n >= 36 && n <= sizeof(g.beacon)) {
        memcpy(g.beacon, b, n);
        g.beacon_n = n;
        bc = &g.vif->bss_conf;
        rc = 0;
        if (!g.ap) {   /* as ieee80211_start_ap(), the rest from the beacon itself */
            const u8* tim = find_ie(b + 36, n - 36, WLAN_EID_TIM);
            const u8* ssid = find_ie(b + 36, n - 36, WLAN_EID_SSID);
            bc->beacon_int = get_unaligned_le16(b + 32);
            bc->dtim_period = tim && tim[1] >= 2 ? tim[3] : 1;
            bc->basic_rates = rates(b + 36, n - 36, 1);
            bc->use_short_slot = g.band == NL80211_BAND_5GHZ || (get_unaligned_le16(b + 34) & 0x0400);
            bc->qos = 1;
            bc->enable_beacon = 1;
            if (ssid && ssid[1] <= IEEE80211_MAX_SSID_LEN) {
                memcpy(g.vif->cfg.ssid, ssid + 2, ssid[1]);
                g.vif->cfg.ssid_len = ssid[1];
            }
            rc = g.ops->start_ap(g.hw, g.vif, bc);
            if (!rc) {
                g.ops->link_info_changed(g.hw, g.vif, bc, BSS_CHANGED_BEACON_INT | BSS_CHANGED_BEACON |
                                                              BSS_CHANGED_BEACON_ENABLED | BSS_CHANGED_SSID |
                                                              BSS_CHANGED_BASIC_RATES | BSS_CHANGED_QOS);
                for (i = 0; i < 4; ++i) {
                    struct ieee80211_tx_queue_params q;
                    memset(&q, 0, sizeof(q));
                    q.aifs = (u8)edca[i][0];
                    q.cw_min = edca[i][1];
                    q.cw_max = edca[i][2];
                    q.txop = edca[i][3];
                    g.ops->conf_tx(g.hw, g.vif, 0, (u16)i, &q);
                }
                g.ops->link_info_changed(g.hw, g.vif, bc, BSS_CHANGED_ERP_SLOT);
                g.ap = 1;
            } else
                rtw88_log("the access point did not start (%d)", rc);
        } else   /* a new TIM: the beacon into the chip again, as mac80211 for hostapd's new beacon */
            g.ops->link_info_changed(g.hw, g.vif, bc, BSS_CHANGED_BEACON);
        run_works(0);
        if (g.gone)
            rc = -1;
    }
    pthread_mutex_unlock(&g_m);
    return rc ? -1 : 0;
}

static int tx(const unsigned char* f, unsigned n)
{
    static const u8 ac[8] = {IEEE80211_AC_BE, IEEE80211_AC_BK, IEEE80211_AC_BK, IEEE80211_AC_BE,   /* ieee802_1d_to_ac */
                             IEEE80211_AC_VI, IEEE80211_AC_VI, IEEE80211_AC_VO, IEEE80211_AC_VO};
    struct ieee80211_tx_control c;
    struct sk_buff* s;
    int rc = -1;
    pthread_mutex_lock(&g_m);
    if (g.ap && !g.gone && n >= 24 && (s = dev_alloc_skb(g.hw->extra_tx_headroom + 64 + n)) != 0) {
        struct ieee80211_tx_info* info = IEEE80211_SKB_CB(s);
        skb_reserve(s, g.hw->extra_tx_headroom + 32);
        skb_put_data(s, f, n);
        info->control.vif = g.vif;
        info->band = (u32)g.band;
        if (is_multicast_ether_addr(f + 4))
            info->flags |= IEEE80211_TX_CTL_NO_ACK;
        /* EAPOL (nbt_wifi's 4-way handshake): mac80211 marks it so (rtw89 tells its Bluetooth coexistence) */
        if ((f[0] & 0x0c) == 0x08 && !(f[1] & 0x40)) {
            const unsigned h = (f[0] & 0x8c) == 0x88 ? 26 : 24;
            if (n >= h + 8 && f[h] == 0xaa && f[h + 6] == 0x88 && f[h + 7] == 0x8e)
                info->control.flags |= IEEE80211_TX_CTRL_PORT_CTRL_PROTO;
        }
        s->priority = (f[0] & 0x8c) == 0x88 && n >= 26 ? f[24] & 7u : 0;   /* a QoS data frame's TID */
        s->queue_mapping = ac[s->priority];
        memset(&c, 0, sizeof(c));
        c.sta = ieee80211_find_sta(g.vif, f + 4);
        g.ops->tx(g.hw, &c, s);   /* out on its bulk-out pipe before this returns */
        run_works(0);
        rc = g.gone ? -1 : 0;
    }
    pthread_mutex_unlock(&g_m);
    return rc;
}

/* a station through mac80211's states, as hostapd's station add / authorize and removal walk it */
static void sta_walk(struct ieee80211_sta* sta, enum ieee80211_sta_state from, enum ieee80211_sta_state to)
{
    while (from != to) {
        const enum ieee80211_sta_state next = to > from ? from + 1 : from - 1;
        int rc = g.ops->sta_state(g.hw, g.vif, sta, from, next);
        if (rc && to > from) {
            rtw88_log("station state %d to %d: %d", (int)from, (int)next, rc);
            return;
        }
        from = next;
    }
}

static void sta(const struct ap_sta* s, int joined)
{
    struct ieee80211_sta* st;
    pthread_mutex_lock(&g_m);
    if (g.sta) {
        sta_walk(g.sta, IEEE80211_STA_AUTHORIZED, IEEE80211_STA_NOTEXIST);
        free(g.sta);
        g.sta = 0;
    }
    if (joined && g.vif && !g.gone &&
        (st = (struct ieee80211_sta*)calloc(1, sizeof(*st) + (size_t)g.hw->sta_data_size)) != 0) {
        struct ieee80211_link_sta* l = &st->deflink;
        memcpy(st->addr, s->mac, ETH_ALEN);
        st->aid = (u16)s->aid;
        st->wme = (bool)!!s->qos;
        st->max_rx_aggregation_subframes = 64;
        st->max_amsdu_subframes = 1;
        st->link[0] = l;
        l->sta = st;
        l->link_id = 0;
        memcpy(l->addr, s->mac, ETH_ALEN);
        l->supp_rates[g.band] = ether_addr_equal(g.peer, s->mac) ? g.peer_rates : 0;
        if (!l->supp_rates[g.band])
            l->supp_rates[g.band] = g.vif->bss_conf.basic_rates;
        l->smps_mode = IEEE80211_SMPS_OFF;
        l->rx_nss = s->ht && s->ht2ss ? 2 : 1;
        l->bandwidth = s->ht40 ? IEEE80211_STA_RX_BW_40 : IEEE80211_STA_RX_BW_20;
        l->agg.max_amsdu_len = l->agg.max_rc_amsdu_len = 3839;
        if (s->ht) {   /* HT 20/40 MHz, 1x1 or 2x2 MIMO */
            l->ht_cap.ht_supported = 1;
            l->ht_cap.cap = (s->sgi20 ? IEEE80211_HT_CAP_SGI_20 : 0) | (s->ht40 ? IEEE80211_HT_CAP_SUP_WIDTH_20_40 : 0) |
                            (s->sgi40 ? IEEE80211_HT_CAP_SGI_40 : 0);
            l->ht_cap.ampdu_factor = IEEE80211_HT_MAX_AMPDU_64K;
            l->ht_cap.mcs.rx_mask[0] = 0xff;
            if (s->ht2ss)
                l->ht_cap.mcs.rx_mask[1] = 0xff;
        }
        g.sta = st;
        sta_walk(st, IEEE80211_STA_NOTEXIST, IEEE80211_STA_AUTHORIZED);
    }
    run_works(0);
    pthread_mutex_unlock(&g_m);
}

static int rx(void (*frame)(const unsigned char* f, unsigned n))
{
    struct sk_buff_head q;
    struct sk_buff* s;
    int n, k = 0;
    if (g.gone || !g.hw) {
        usleep(100000);
        return g.gone ? -1 : 0;
    }
    pthread_mutex_lock(&g_in_m);
    n = read_in(500);
    pthread_mutex_unlock(&g_in_m);
    if (!n && !g.in)
        usleep(100000);   /* no urb waiting (rtw89 submits them again from its rx work) */
    pthread_mutex_lock(&g_m);
    if (g.hw) {
        complete_done();
        run_works(0);
    }
    skb_queue_head_init(&q);
    while ((s = skb_dequeue(&g.rx)) != 0)
        skb_queue_tail(&q, s);
    n = g.gone ? -1 : 0;
    pthread_mutex_unlock(&g_m);
    while ((s = skb_dequeue(&q)) != 0) {
        frame(s->data, s->len);
        kfree_skb(s);
        ++k;
    }
    return n < 0 ? -1 : k;
}

static void stop_locked(void)
{
    pthread_mutex_lock(&g_in_m);   /* no read in flight: its urb lies on g.in or g.done */
    if (g.hw) {
        struct rtw89_dev* d = (struct rtw89_dev*)g.hw->priv;
        struct ieee80211_sta* st = g.sta;
        struct ieee80211_vif* v = g.vif;
        if (st)
            sta_walk(st, IEEE80211_STA_AUTHORIZED, IEEE80211_STA_NOTEXIST);
        g.sta = 0;
        if (g.ap) {
            v->bss_conf.enable_beacon = 0;
            g.ops->stop_ap(g.hw, v, &v->bss_conf);
        }
        if (g.ctx_assigned)
            g.ops->unassign_vif_chanctx(g.hw, v, &v->bss_conf, g.ctx);
        if (g.ctx_added)
            g.ops->remove_chanctx(g.hw, g.ctx);
        if (v)
            g.ops->remove_interface(g.hw, v);
        g.vif = 0;
        if (test_bit(RTW89_FLAG_RUNNING, d->flags))
            g.ops->stop(g.hw, false);
        rtw89_usb_disconnect(&g.intf);   /* frees hw */
        free(st);
        free(v);
        free(g.ctx);
    }
    skb_queue_purge(&g.rx);
    pthread_mutex_lock(&g_q_m);
    g.in = g.done = 0;
    pthread_mutex_unlock(&g_q_m);
    memset(&g, 0, sizeof(g));   /* the works still queued went with rtw89's memory */
    pthread_mutex_unlock(&g_in_m);
}

static void stop(void)
{
    pthread_mutex_lock(&g_m);
    stop_locked();
    pthread_mutex_unlock(&g_m);
}

const struct wifi_drv rtw89_drv = {"rtw89", start, beacon, tx, sta, rx, stop};
