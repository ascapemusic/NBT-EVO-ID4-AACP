/* nbt_wifi: Linux 7.4's mt76 (MediaTek USB: MT7610U, MT7612U, MT7921AU, MT7925U), its files unchanged, on nbt_wifi's
 * stick and access point (wifi_drv.h): what mt76 calls outside itself (kcompat.h, kcompat_mac80211.h: USB, mac80211,
 * cfg80211, works, time, memory) and mac80211's part, for one access point and one station (2026-12-21). Built after
 * rtw88_glue.c (ghreyy59's rtw88 glue, upstream's).
 * SPDX-License-Identifier: ISC (as mt76)
 *
 * One lock (g_m) around every entry into mt76. The lock is let go only where Linux would sleep: a USB control or
 * synchronous bulk transfer, msleep, a kernel mutex held by another entry, and the waits (wait_event_timeout, completions:
 * mt76k_pump). Spinlocks are empty: mt76 never sleeps holding one, so the lock is never let go inside one.
 * Works, timers, hrtimers, tasklets, NAPI polls and mt76's worker threads (mt76_worker: one round of __mt76_worker_fn
 * per wake-up) are all works here, run in order when due at the end of each entry; nbt_wifi's rx() is the clock: it
 * waits at most until the next one is due. Inside a wait (mt76k_pump) only the interrupt-like ones run (NAPI, workers,
 * timers, tasklets), not process-context works: those may want a mutex the waiting caller holds.
 * USB: a bulk-out urb completes before usb_submit_urb() returns. Bulk-in urbs wait in order, per pipe; one reader thread
 * per bulk-in pipe reads into the oldest urb's buffer with the lock let go, then completes it under the lock (mt76
 * completes them strictly in order). So an MCU answer (MT7921AU/MT7925U: their command-response pipe) arrives while mt76
 * waits for it. Received frames go to nbt_wifi from rx(), once the lock is let go.
 */
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <mt76.h>
#include "wifi_ap.h"
#include "wifi_drv.h"
#include "wifi_usb.h"

/* the chips' USB drivers (module_usb_driver in kcompat_mac80211.h): mt76x0/usb.c, mt76x2/usb.c, mt7921/usb.c,
 * mt7925/usb.c */
extern struct usb_driver *mt76k_mt76x0_driver, *mt76k_mt76x2u_driver, *mt76k_mt7921u_driver, *mt76k_mt7925u_driver;

/* from files left out (debugfs, PCIe/MMIO, DMA): what the USB drivers still name */
struct mt76x02_dev;
struct mt792x_dev;
void mt76x02_init_debugfs(struct mt76x02_dev* dev);
void mt76x02_wdt_work(struct work_struct* work);
int mt7921_init_debugfs(struct mt792x_dev* dev);
int mt7925_init_debugfs(struct mt792x_dev* dev);
int mt792x_wpdma_reinit_cond(struct mt792x_dev* dev);

#define NIN 4      /* bulk-in pipes (wusb_nin) */
#define PGH 256    /* page lookup buckets */
#define NRUN 32    /* works running at once (nested waits, several threads) */
#define NFRAMES 512

struct ent {       /* one thread's stay in the driver */
    int nest;      /* > 0: inside a wait (mt76k_pump) */
    struct task_struct* cur;
};
struct frame {
    struct frame* next;
    unsigned n;
    u8 f[1];
};
struct later {
    struct later* next;
    void* p;
};
struct mt76k_hw {  /* ieee80211_alloc_hw's block; wiphy last (its priv[]), then the driver's part */
    struct ieee80211_hw hw;
    struct wiphy wiphy;
};

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv;
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static pthread_t g_owner;
static volatile int g_owned;
static struct ent* g_ent;

static struct {
    struct wusb* u;
    const struct wifi_fw* fw;
    unsigned nfw;
    struct firmware fws[8];
    int gone, quit, inside, probed, registered, started, vif_added, ctx_added, ctx_assigned, ap;
    enum nl80211_band band;
    struct usb_bus bus;
    struct usb_device udev;
    struct usb_host_endpoint ep[12];
    struct usb_host_interface alt;
    struct usb_interface intf;
    struct usb_driver* drv;
    signed char in_idx[16], out_idx[16];   /* endpoint number -> wusb pipe */
    struct urb *inq[NIN], *inflight[NIN];   /* submitted bulk-in urbs, oldest first; the one being read */
    pthread_t rd[NIN];
    unsigned nrd;
    const struct ieee80211_ops* ops;
    struct ieee80211_hw* hw;
    struct ieee80211_vif* vif;
    struct ieee80211_chanctx_conf* ctx;
    struct ieee80211_sta* sta;
    enum ieee80211_sta_state sta_state;
    struct cfg80211_chan_def def;
    struct wireless_dev wdev;
    struct work_struct* works;   /* queued, oldest first */
    struct { struct work_struct* w; pthread_t t; int used; } run[NRUN];
    int running;
    struct rcu_head* rcu;
    struct later* later;
    void** devm;
    unsigned ndevm, capdevm;
    struct page* pages[PGH];
    struct frame *fhead, *ftail;
    unsigned nframes, dropped;
    u8 beacon[1024];
    unsigned beacon_n;
    u8 peer[ETH_ALEN];   /* the last (re)association request's station, and its rates */
    u32 peer_rates;
} g;

volatile unsigned long jiffies;
struct task_struct* mt76k_current;
struct workqueue_struct mt76k_wq;
const unsigned char rfc1042_header[6] = {0xaa, 0xaa, 0x03, 0x00, 0x00, 0x00};
const unsigned char bridge_tunnel_header[6] = {0xaa, 0xaa, 0x03, 0x00, 0x00, 0xf8};

/* ---- time, log ---- */

static long long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

long long mt76k_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

void mt76k_tick(void)
{
    jiffies = (unsigned long)now_ms();   /* HZ is 1000 */
}

void mt76k_log(const char* fmt, ...)   /* as nbt_wifi's say(): one line, time first; at most 20 lines a second */
{
    static long long t0;
    static int n, left;
    struct timespec ts;
    char b[256];
    size_t k;
    va_list a;
    const long long t = now_ms();
    if (t - t0 >= 1000) {
        if (left)
            printf("%5ld.%03ld mt76: (%d lines left out)\n", (long)(t / 1000 % 100000), (long)(t % 1000), left);
        t0 = t;
        n = left = 0;
    }
    if (++n > 20) {
        ++left;
        return;
    }
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    k = strlen(b);
    while (k && b[k - 1] == '\n')
        b[--k] = 0;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    printf("%5ld.%03ld mt76: %s\n", (long)ts.tv_sec % 100000, ts.tv_nsec / 1000000, b);
}

/* ---- the lock ---- */

static void init_cv(void)
{
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&g_cv, &a);
    pthread_condattr_destroy(&a);
}

static void own(struct ent* e)
{
    g_owner = pthread_self();
    g_owned = 1;
    g_ent = e;
    mt76k_current = e ? e->cur : 0;
    mt76k_tick();
}

static int mine(void)
{
    return g_owned && pthread_equal(g_owner, pthread_self());
}

static void enter(struct ent* e)
{
    pthread_once(&g_once, init_cv);
    e->nest = 0;
    e->cur = 0;
    pthread_mutex_lock(&g_m);
    own(e);
    ++g.inside;
}

static void rcu_flush(void);

static void leave(struct ent* e)
{
    (void)e;
    rcu_flush();
    --g.inside;
    g_owned = 0;
    g_ent = 0;
    mt76k_current = 0;
    pthread_mutex_unlock(&g_m);
}

static void wake(void)
{
    pthread_cond_broadcast(&g_cv);
}

/* the lock let go for at most ms, or until something changes (wake) */
static void wait_cv(long long ms)
{
    struct ent* e = g_ent;
    struct timespec t;
    if (!mine()) {   /* not inside the driver: a plain sleep */
        usleep((useconds_t)(ms > 0 ? ms : 1) * 1000);
        return;
    }
    if (e)
        e->cur = mt76k_current;
    g_owned = 0;
    g_ent = 0;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (ms < 1)
        ms = 1;
    t.tv_sec += (time_t)(ms / 1000);
    t.tv_nsec += (long)(ms % 1000) * 1000000;
    if (t.tv_nsec >= 1000000000) {
        t.tv_nsec -= 1000000000;
        ++t.tv_sec;
    }
    pthread_cond_timedwait(&g_cv, &g_m, &t);
    own(e);
}

/* the lock let go around a blocking call (USB, sleep), as Linux sleeps there */
static struct ent* let_go(int* rel)
{
    struct ent* e = g_ent;
    *rel = mine();
    if (!*rel)
        return 0;
    if (e)
        e->cur = mt76k_current;
    g_owned = 0;
    g_ent = 0;
    pthread_mutex_unlock(&g_m);
    return e;
}

static void take(struct ent* e, int rel)
{
    if (!rel)
        return;
    pthread_mutex_lock(&g_m);
    own(e);
}

static void sleep_us(unsigned long us)
{
    struct timespec t;
    int rel;
    struct ent* e = let_go(&rel);
    t.tv_sec = (time_t)(us / 1000000);
    t.tv_nsec = (long)(us % 1000000) * 1000;
    nanosleep(&t, 0);
    take(e, rel);
}

void mt76k_udelay(unsigned long us)   /* udelay, usleep_range: short ones spin with the lock kept */
{
    if (us < 1000)
        wusb_spin_us((unsigned)us);
    else
        sleep_us(us);
}

void mt76k_msleep(unsigned long ms)
{
    sleep_us(ms * 1000);
}

/* ---- kernel mutexes: an owner and a wait, under the one lock ---- */

void mt76k_mutex_lock(struct mutex* m)
{
    const unsigned long self = (unsigned long)pthread_self();
    long long t0 = 0;
    while (m->locked && m->owner != self) {
        if (!t0)
            t0 = now_ms();
        else if (now_ms() - t0 > 30000) {
            mt76k_log("a mutex held 30 s by another thread: taken anyway");
            break;
        }
        wait_cv(100);
    }
    if (m->locked && m->owner == self)
        mt76k_log("a mutex taken again by its holder (nested wait): let through");
    ++m->locked;
    m->owner = self;
}

int mt76k_mutex_trylock(struct mutex* m)
{
    if (m->locked)
        return 0;
    m->locked = 1;
    m->owner = (unsigned long)pthread_self();
    return 1;
}

void mt76k_mutex_unlock(struct mutex* m)
{
    if (m->locked > 0 && --m->locked == 0)
        m->owner = 0;
    wake();
}

/* ---- works ---- */

static void kthread_fn(struct work_struct* w);

static int running(const struct work_struct* w, int* by_me)
{
    int i;
    for (i = 0; i < NRUN; ++i)
        if (g.run[i].used && g.run[i].w == w) {
            if (by_me)
                *by_me = pthread_equal(g.run[i].t, pthread_self());
            return 1;
        }
    return 0;
}

void mt76k_queue_work(struct work_struct* w, unsigned long delay_ms, int again)
{
    struct work_struct** p;
    if (w->pending) {   /* queue_work(), queue_delayed_work(): a queued work stays as it is; mod_*: moved */
        if (!again)
            return;
        mt76k_cancel_work(w);
    }
    for (p = &g.works; *p; p = &(*p)->next)
        ;
    w->pending = 1;
    w->due = now_ms() + (long long)delay_ms;
    w->next = 0;
    *p = w;
    wake();
}

bool mt76k_cancel_work(struct work_struct* w)   /* cancel_*_sync: also waits while another thread runs it */
{
    struct work_struct** p;
    bool was = 0;
    int by_me = 0;
    long long t0;
    for (p = &g.works; *p; p = &(*p)->next)
        if (*p == w) {
            *p = w->next;
            w->next = 0;
            was = 1;
            break;
        }
    w->pending = 0;
    for (t0 = now_ms(); running(w, &by_me) && !by_me && now_ms() - t0 < 2000;)
        wait_cv(20);
    return was;
}

/* interrupt-like works run inside waits too; process-context ones (INIT_WORK, wiphy works) only outside them */
static int process_ctx(work_func_t f)
{
    return f != mt76k_napi_fire && f != kthread_fn && f != mt76k_timer_fire && f != mt76k_hrtimer_fire &&
           f != mt76k_tasklet_fire;
}

static int run_works(void)
{
    const int all = !g_ent || !g_ent->nest;
    int n;
    for (n = 0; n < 256; ++n) {
        const long long t = now_ms();
        struct work_struct** p;
        struct work_struct* w = 0;
        int slot;
        for (p = &g.works; *p; p = &(*p)->next)
            if ((*p)->due <= t && (all || !process_ctx((*p)->func)) && !running(*p, 0))
                break;
        if (!(w = *p))
            break;
        for (slot = 0; slot < NRUN && g.run[slot].used; ++slot)
            ;
        if (slot == NRUN)
            break;
        *p = w->next;
        w->next = 0;
        w->pending = 0;
        g.run[slot].w = w;
        g.run[slot].t = pthread_self();
        g.run[slot].used = 1;
        ++g.running;
        mt76k_tick();
        w->func(w);   /* may free w: only the slot is touched after it */
        g.run[slot].used = 0;
        --g.running;
        wake();
    }
    return n;
}

void mt76k_run(void)   /* flush_work(), flush_workqueue() */
{
    run_works();
}

static long long next_due(void)   /* ms until the next queued work is due (at most 500) */
{
    const struct work_struct* w;
    long long d = 500;
    const long long t = now_ms();
    for (w = g.works; w; w = w->next)
        if (w->due - t < d)
            d = w->due - t;
    return d < 0 ? 0 : d;
}

void mt76k_pump(int ms)   /* inside wait_event_timeout(): read the stick and run what came of it */
{
    struct ent* e = g_ent;
    if (!mine()) {
        usleep((useconds_t)(ms > 0 ? ms : 1) * 1000);
        return;
    }
    if (e)
        ++e->nest;
    if (!run_works()) {
        wait_cv(ms);
        run_works();
    }
    if (e)
        --e->nest;
}

void mt76k_timer_fire(struct work_struct* w)
{
    struct timer_list* t = container_of(w, struct timer_list, w);
    t->function(t);
}

static void hr_queue(struct hrtimer* t)
{
    const long long d = (t->expires - mt76k_ns() + 500000) / 1000000;
    mt76k_queue_work(&t->w, (unsigned long)(d > 0 ? d : 0), 1);
}

void mt76k_hrtimer_fire(struct work_struct* w)
{
    struct hrtimer* t = container_of(w, struct hrtimer, w);
    if (t->function(t) == HRTIMER_RESTART)
        hr_queue(t);
}

void mt76k_hrtimer_start(struct hrtimer* t, ktime_t time, int mode)
{
    t->expires = (mode & HRTIMER_MODE_REL) ? (ktime_t)mt76k_ns() + time : time;
    hr_queue(t);
}

void mt76k_tasklet_fire(struct work_struct* w)
{
    struct tasklet_struct* t = container_of(w, struct tasklet_struct, w);
    if (t->disabled > 0) {
        mt76k_queue_work(w, 1, 0);
        return;
    }
    if (t->callback)
        t->callback(t);
    else if (t->func)
        t->func(t->data);
}

void mt76k_napi_fire(struct work_struct* w)
{
    struct napi_struct* n = container_of(w, struct napi_struct, w);
    if (n->enabled && n->poll && n->poll(n, n->weight) >= n->weight)
        mt76k_queue_work(w, 0, 0);   /* more to do */
}

void mt76k_wiphy_work_fire(struct work_struct* w)
{
    struct wiphy_work* k = container_of(w, struct wiphy_work, w);
    if (k->func)
        k->func(k->wiphy, k);
}

/* mt76's worker threads (util.c's __mt76_worker_fn): one round per wake-up, as a work. schedule() ends the round */
static void kthread_fn(struct work_struct* w)
{
    struct task_struct* t = container_of(w, struct task_struct, w);
    struct task_struct* was = mt76k_current;
    if (t->stop)
        return;
    t->round_done = 0;
    mt76k_current = t;
    t->fn(t->data);
    mt76k_current = was;
}

struct task_struct* mt76k_kthread(int (*fn)(void* data), void* data)
{
    struct task_struct* t = (struct task_struct*)calloc(1, sizeof(*t));
    if (!t)
        return (struct task_struct*)ERR_PTR(-ENOMEM);
    INIT_WORK(&t->w, kthread_fn);
    t->fn = fn;
    t->data = data;
    mt76k_queue_work(&t->w, 0, 0);   /* kthread_run(): it starts (and sleeps at once: nothing scheduled) */
    return t;
}

void mt76k_kthread_stop(struct task_struct* t)
{
    if (!t || IS_ERR(t))
        return;
    t->stop = 1;
    mt76k_cancel_work(&t->w);
    if (running(&t->w, 0))
        mt76k_log("a worker stopped while it runs: kept");   /* a small leak, not a use after free */
    else
        free(t);
}

/* ---- RCU: callbacks and frees once no other thread is inside the driver ---- */

void mt76k_call_rcu(struct rcu_head* h, void (*f)(struct rcu_head* h))
{
    h->func = f;
    h->next = g.rcu;
    g.rcu = h;
}

void mt76k_kfree_later(void* p)
{
    struct later* l;
    if (!p)
        return;
    if (!(l = (struct later*)malloc(sizeof(*l))))
        return;   /* kept: freeing it now could be too early */
    l->p = p;
    l->next = g.later;
    g.later = l;
}

static void rcu_flush(void)
{
    if (g.inside > 1 || g.running)
        return;
    while (g.rcu || g.later) {
        struct rcu_head* h = g.rcu;
        struct later* l = g.later;
        g.rcu = 0;
        g.later = 0;
        while (h) {
            struct rcu_head* n = h->next;
            h->func(h);
            h = n;
        }
        while (l) {
            struct later* n = l->next;
            free(l->p);
            free(l);
            l = n;
        }
    }
}

/* ---- memory ---- */

void* mt76k_devm(void* p)   /* freed at stop(), after the driver's disconnect */
{
    if (p && g.ndevm == g.capdevm) {
        const unsigned c = g.capdevm ? g.capdevm * 2 : 64;
        void** n = (void**)realloc(g.devm, c * sizeof(void*));
        if (!n)
            return p;   /* not freed later: a small leak, not a crash */
        g.devm = n;
        g.capdevm = c;
    }
    if (p)
        g.devm[g.ndevm++] = p;
    return p;
}

char* mt76k_asprintf(const char* fmt, ...)
{
    va_list a;
    char* s;
    int n;
    va_start(a, fmt);
    n = vsnprintf(0, 0, fmt, a);
    va_end(a);
    if (n < 0 || !(s = (char*)malloc((size_t)n + 1)))
        return 0;
    va_start(a, fmt);
    vsnprintf(s, (size_t)n + 1, fmt, a);
    va_end(a);
    return s;
}

void mt76k_random(void* p, size_t n)
{
    static int seeded;
    u8* b = (u8*)p;
    size_t i;
    if (!seeded) {
        srand((unsigned)mt76k_ns());
        seeded = 1;
    }
    for (i = 0; i < n; ++i)
        b[i] = (u8)(rand() >> 7);
}

void mt76k_sort(void* base, size_t num, size_t size, int (*cmp)(const void* a, const void* b), void* swap_fn)
{
    char* b = (char*)base;
    char* t = (char*)malloc(size ? size : 1);
    size_t i, j;
    (void)swap_fn;
    if (!t)
        return;
    for (i = 1; i < num; ++i) {   /* insertion sort: mt76 sorts a few entries */
        memcpy(t, b + i * size, size);
        for (j = i; j > 0 && cmp(b + (j - 1) * size, t) > 0; --j)
            memcpy(b + j * size, b + (j - 1) * size, size);
        memcpy(b + j * size, t, size);
    }
    free(t);
}

int mt76k_idr_alloc(struct idr* i, void* ptr, int start, int end)
{
    int id;
    if (end <= 0)
        end = 0x7fffffff;
    if (start < 0)
        start = 0;
    for (id = start; id < end; ++id) {
        if (id >= i->n) {
            const int n = id < 32 ? 64 : id * 2;
            void** p = (void**)realloc(i->p, (size_t)n * sizeof(void*));
            if (!p)
                return -ENOMEM;
            memset(p + i->n, 0, (size_t)(n - i->n) * sizeof(void*));
            i->p = p;
            i->n = n;
        }
        if (!i->p[id]) {
            i->p[id] = ptr;
            return id;
        }
    }
    return -ENOSPC;
}

void* mt76k_idr_remove(struct idr* i, int id)
{
    void* p;
    if (id < 0 || id >= i->n)
        return 0;
    p = i->p[id];
    i->p[id] = 0;
    return p;
}

void* mt76k_idr_find(const struct idr* i, int id)
{
    return id >= 0 && id < i->n ? i->p[id] : 0;
}

void* mt76k_idr_get_next(const struct idr* i, int* id)
{
    int k;
    for (k = *id < 0 ? 0 : *id; k < i->n; ++k)
        if (i->p[k]) {
            *id = k;
            return i->p[k];
        }
    return 0;
}

int mt76k_request_firmware(const struct firmware** fw, const char* name)
{
    const char* want = strrchr(name, '/') ? strrchr(name, '/') + 1 : name;
    unsigned i;
    for (i = 0; i < g.nfw && i < ARRAY_SIZE(g.fws); ++i) {
        const char* have = strrchr(g.fw[i].name, '/') ? strrchr(g.fw[i].name, '/') + 1 : g.fw[i].name;
        if (!strcmp(have, want)) {   /* nbt_wifi read it and checked its size and SHA-256 */
            g.fws[i].data = g.fw[i].data;
            g.fws[i].size = g.fw[i].size;
            *fw = &g.fws[i];
            mt76k_log("firmware %s: %u bytes", name, g.fw[i].size);
            return 0;
        }
    }
    *fw = 0;
    mt76k_log("firmware %s: not given", name);
    return -ENOENT;
}

/* ---- pages: a malloc'ed buffer each, found again from any pointer into it ---- */

static unsigned pg_key(uintptr_t a)
{
    return (unsigned)((a >> 12) % PGH);
}

struct page* mt76k_page_alloc(unsigned size, struct page_pool* pp)
{
    struct page* pg = (struct page*)calloc(1, sizeof(*pg));
    unsigned k;
    if (!pg)
        return 0;
    if (!(pg->addr = malloc(size ? size : 1))) {
        free(pg);
        return 0;
    }
    pg->size = size ? size : 1;
    pg->refs = 1;
    pg->pp = pp;
    k = pg_key((uintptr_t)pg->addr);
    pg->next = g.pages[k];
    g.pages[k] = pg;
    return pg;
}

struct page* mt76k_virt_to_page(const void* p)
{
    const uintptr_t a = (uintptr_t)p;
    uintptr_t back;
    for (back = 0; back <= 16 && back <= (a >> 12); ++back) {   /* pages up to 64 KB */
        struct page* pg;
        for (pg = g.pages[pg_key(a - (back << 12))]; pg; pg = pg->next)
            if ((uintptr_t)pg->addr <= a && a < (uintptr_t)pg->addr + pg->size)
                return pg;
    }
    return 0;
}

void mt76k_page_put(struct page* pg)
{
    struct page** p;
    if (!pg || --pg->refs > 0)
        return;
    for (p = &g.pages[pg_key((uintptr_t)pg->addr)]; *p; p = &(*p)->next)
        if (*p == pg) {
            *p = pg->next;
            break;
        }
    free(pg->addr);
    free(pg);
}

struct page_pool* mt76k_page_pool_create(const struct page_pool_params* p)
{
    struct page_pool* pp = (struct page_pool*)calloc(1, sizeof(*pp));
    if (pp && p)
        pp->p = *p;
    return pp;
}

/* ---- sk_buff: linear; a fragment added is copied in ---- */

static struct sk_buff* skb_on(u8* buf, unsigned cap, struct page* pg)
{
    struct sk_buff* s = (struct sk_buff*)calloc(1, sizeof(*s));
    if (!s)
        return 0;
    s->head = s->data = s->tail_ptr = buf;
    s->end_ptr = buf + cap;
    s->cap = cap;
    s->pool_page = pg;
    s->truesize = SKB_TRUESIZE(cap);
    s->users.counter = 1;
    return s;
}

static void skb_buf_free(struct sk_buff* s)
{
    if (s->pool_page)
        mt76k_page_put(s->pool_page);
    else
        free(s->head);
    s->pool_page = 0;
    s->head = 0;
}

struct sk_buff* mt76k_alloc_skb(unsigned size)
{
    u8* b = (u8*)malloc(size ? size : 1);
    struct sk_buff* s = b ? skb_on(b, size, 0) : 0;
    if (!s)
        free(b);
    return s;
}

struct sk_buff* mt76k_build_skb(void* data, unsigned size)   /* a page pool buffer (mt76u_build_rx_skb) */
{
    static int said;
    struct page* pg = mt76k_virt_to_page(data);
    const unsigned over = SKB_DATA_ALIGN(sizeof(struct skb_shared_info));
    unsigned cap = size > over ? size - over : size;
    if (pg && (u8*)data + cap > (u8*)pg->addr + pg->size)
        cap = (unsigned)((u8*)pg->addr + pg->size - (u8*)data);
    if (!pg && !said++)
        mt76k_log("build_skb: a buffer from no page (kept, never freed)");
    if (!pg) {   /* not ours to free: a copy */
        struct sk_buff* s = mt76k_alloc_skb(cap);
        if (s)
            memcpy(s->head, data, cap);
        return s;
    }
    return skb_on((u8*)data, cap, pg);
}

void mt76k_kfree_skb(struct sk_buff* s)
{
    struct sk_buff* f;
    unsigned i;
    if (!s)
        return;
    if (s->users.counter > 1) {
        --s->users.counter;
        return;
    }
    f = s->shinfo.frag_list;
    s->shinfo.frag_list = 0;
    while (f) {
        struct sk_buff* n = f->next;
        mt76k_kfree_skb(f);
        f = n;
    }
    for (i = 0; i < s->shinfo.nr_frags && i < MAX_SKB_FRAGS; ++i)
        mt76k_page_put(s->shinfo.frags[i].pg);
    skb_buf_free(s);
    free(s);
}

int mt76k_skb_grow(struct sk_buff* s, unsigned head, unsigned tail)
{
    const unsigned old = (unsigned)(s->end_ptr - s->head), hr = (unsigned)(s->data - s->head);
    const unsigned used = (unsigned)(s->tail_ptr - s->data);
    const unsigned cap = head + old + tail;
    u8* b = (u8*)malloc(cap ? cap : 1);
    if (!b)
        return -ENOMEM;
    memcpy(b + head, s->head, old);
    skb_buf_free(s);
    s->head = b;
    s->data = b + head + hr;
    s->tail_ptr = s->data + used;
    s->end_ptr = b + cap;
    s->cap = cap;
    s->mac_header = (u16)(s->mac_header + head);
    s->network_header = (u16)(s->network_header + head);
    s->transport_header = (u16)(s->transport_header + head);
    return 0;
}

struct sk_buff* mt76k_skb_copy(const struct sk_buff* s, unsigned head, unsigned tail)
{
    const unsigned hr = (unsigned)(s->data - s->head) + head;
    const unsigned tr = (unsigned)(s->end_ptr - s->tail_ptr) + tail;
    struct sk_buff* n = mt76k_alloc_skb(hr + s->len + tr);
    if (!n)
        return 0;
    skb_reserve(n, (int)hr);
    skb_put_data(n, s->data, s->len);
    memcpy(n->cb, s->cb, sizeof(n->cb));
    n->priority = s->priority;
    n->queue_mapping = s->queue_mapping;
    n->protocol = s->protocol;
    n->dev = s->dev;
    n->hash = s->hash;
    n->mark = s->mark;
    n->tstamp = s->tstamp;
    n->mac_len = s->mac_len;
    return n;
}

void mt76k_skb_add_rx_frag(struct sk_buff* s, struct page* pg, unsigned off, unsigned size)
{
    if (pg && off + size <= pg->size)
        skb_put_data(s, (u8*)pg->addr + off, size);
    mt76k_page_put(pg);   /* the skb had the caller's reference */
}

struct net_device* mt76k_alloc_netdev(int priv)
{
    const size_t a = ALIGN(sizeof(struct net_device), (size_t)32);
    struct net_device* d = (struct net_device*)calloc(1, a + (size_t)(priv > 0 ? priv : 0));
    if (d)
        d->priv = (char*)d + a;
    return d;
}

/* ---- linux/usb.h over wifi_usb.h ---- */

static int pipe_idx(unsigned pipe)
{
    const unsigned ep = usb_pipeendpoint(pipe) & 15;
    return usb_pipein(pipe) ? g.in_idx[ep] : g.out_idx[ep];
}

static int gone_rc(int rc)
{
    if (rc == ENXIO || rc == -ENXIO || wusb_gone(g.u))
        g.gone = 1;
    return g.gone;
}

struct urb* mt76k_usb_alloc_urb(void)
{
    struct urb* u = (struct urb*)calloc(1, sizeof(*u));
    if (u)
        u->alloced = 1;
    return u;
}

static int unqueue(struct urb* u)   /* out of its pipe's queue: it was there */
{
    int i;
    for (i = 0; i < NIN; ++i) {
        struct urb** p;
        for (p = &g.inq[i]; *p; p = &(*p)->qnext)
            if (*p == u) {
                *p = u->qnext;
                u->qnext = 0;
                u->queued = 0;
                return 1;
            }
    }
    return 0;
}

void mt76k_usb_kill_urb(struct urb* u)
{
    int i, was;
    long long t0 = now_ms();
    if (!u)
        return;
    was = unqueue(u);
    for (i = 0; i < NIN; ++i)
        while (g.inflight[i] == u && now_ms() - t0 < 2000)   /* its reader: at most 100 ms more */
            wait_cv(20);
    if (was) {
        u->status = -ENOENT;
        u->actual_length = 0;
        if (u->complete)
            (u->complete)(u);
    }
}

void mt76k_usb_free_urb(struct urb* u)
{
    if (!u)
        return;
    if (u->queued)
        mt76k_usb_kill_urb(u);
    free(u);   /* mt76 allocates its urbs itself (kzalloc + usb_init_urb) and frees them here */
}

int mt76k_usb_submit_urb(struct urb* u)
{
    const int i = pipe_idx(u->pipe);
    int rc;
    if (g.gone)
        return -ENODEV;
    if (atomic_read(&u->reject) > 0)
        return -EPERM;
    if (i < 0)
        return -EINVAL;
    if (u->num_sgs) {   /* scatter-gather is off (usb_bus.sg_tablesize 0): never here */
        mt76k_log("an urb with %d scatter-gather entries: refused", u->num_sgs);
        return -EINVAL;
    }
    if (usb_pipein(u->pipe)) {   /* waits in order for its pipe's reader */
        struct urb** p;
        if (u->queued)
            return -EBUSY;
        for (p = &g.inq[i]; *p; p = &(*p)->qnext)
            ;
        u->qnext = 0;
        u->queued = 1;
        u->status = -EINPROGRESS;
        *p = u;
        wake();
        return 0;
    }
    /* bulk-out: done before returning (mt76 submits under its queue's spinlock: the lock stays held) */
    rc = wusb_out(g.u, (unsigned)i, u->transfer_buffer, u->transfer_buffer_length, 1000);
    if (rc && gone_rc(rc))
        return -ENODEV;
    u->status = rc ? (rc == ETIMEDOUT ? -ETIMEDOUT : -EIO) : 0;
    u->actual_length = rc ? 0 : u->transfer_buffer_length;
    if (u->complete)
        (u->complete)(u);
    return 0;
}

int mt76k_usb_control_msg(struct usb_device* d, unsigned pipe, u8 req, u8 type, u16 value, u16 index, void* data, u16 n,
                          int timeout)
{
    const unsigned ms = timeout > 0 ? (unsigned)timeout : 5000u;
    /* MT7921AU, MT7925U: after ten failures, which take no time when each is an error at once, mt76 gives the stick up for
     * good. Whether it hangs is found out over some seconds, in wifi_usb.c: so each of the ten is up to five, at their pace. The second comes at once: one lost request must not hold up a stick that works */
    const int tries = g.hw && ((struct mt76_dev*)g.hw->priv)->usb.ctrl_timeout ? 5 : 1;
    int n_try = 0;
    struct ent* e;
    int rel, rc;
    (void)d, (void)pipe;
    if (g.gone)
        return -ENODEV;
    e = let_go(&rel);
    for (;;) {
        const long long t0 = now_ms();
        rc = wusb_ctrl(g.u, type, req, value, index, data, n, ms);
        if (rc >= 0 || rc == -ENXIO)
            break;
        while (n_try && now_ms() - t0 < (long long)ms && !wusb_wedged(g.u))
            usleep(10000);
        if (++n_try >= tries)
            break;
    }
    take(e, rel);
    if (rc < 0 && gone_rc(rc))
        return -ENODEV;
    return rc == -EPROTO ? -EIO : rc;   /* EPROTO is "unplugged" to mt76, for good */
}

/* mt76 has given the stick up and asks for a USB reset: here the program starts anew (while it starts: the stick is opened anew) */
void mt76k_usb_queue_reset(void)
{
    wusb_give_up(g.u);
    g.gone = 1;
}

int mt76k_usb_bulk_msg(struct usb_device* d, unsigned pipe, void* data, int n, int* actual, int timeout)
{
    const int i = pipe_idx(pipe);
    const unsigned ms = timeout > 0 ? (unsigned)timeout : 5000u;
    struct ent* e;
    int rel, rc;
    (void)d;
    if (actual)
        *actual = 0;
    if (g.gone)
        return -ENODEV;
    if (i < 0 || n < 0)
        return -EINVAL;
    e = let_go(&rel);
    rc = usb_pipein(pipe) ? wusb_in_pipe(g.u, (unsigned)i, data, (unsigned)n, ms)
                          : wusb_out(g.u, (unsigned)i, data, (unsigned)n, ms);
    take(e, rel);
    if (usb_pipein(pipe)) {
        if (rc < 0) {
            g.gone = 1;
            return -ENODEV;
        }
        if (!rc)
            return -ETIMEDOUT;
        if (actual)
            *actual = rc;
        return 0;
    }
    if (rc && gone_rc(rc))
        return -ENODEV;
    if (rc)
        return rc == ETIMEDOUT ? -ETIMEDOUT : -EIO;
    if (actual)
        *actual = n;
    return 0;
}

/* one per bulk-in pipe: its oldest urb's transfer, read with the lock let go, completed under it in order */
static void* reader(void* arg)
{
    const unsigned i = (unsigned)(uintptr_t)arg;
    struct ent e;
    enter(&e);
    --g.inside;   /* a reader holds no driver state while it waits: not counted (stop(), RCU) */
    while (!g.quit) {
        struct urb* u = g.inq[i];
        void* buf;
        unsigned len;
        int n, rel;
        struct ent* was;
        if (!u || g.gone) {
            wait_cv(200);
            continue;
        }
        g.inflight[i] = u;
        buf = u->transfer_buffer;
        len = u->transfer_buffer_length;
        was = let_go(&rel);
        n = buf && len ? wusb_in_pipe(g.u, i, buf, len, 100) : 0;
        take(was, rel);
        g.inflight[i] = 0;
        if (n < 0)
            g.gone = 1;
        else if (n > 0 && g.inq[i] == u) {   /* still the oldest: not killed meanwhile */
            g.inq[i] = u->qnext;
            u->qnext = 0;
            u->queued = 0;
            u->status = 0;
            u->actual_length = (u32)n;
            if (u->complete)
                (u->complete)(u);   /* mt76u_complete_rx: NAPI or its rx worker scheduled */
        }
        wake();
        if (!n && !buf)
            wait_cv(100);
    }
    g_owned = 0;
    g_ent = 0;
    pthread_mutex_unlock(&g_m);
    return 0;
}

/* ---- cfg80211 ---- */

int ieee80211_channel_to_freq_khz(int chan, enum nl80211_band band)
{
    switch (band) {
    case NL80211_BAND_2GHZ:
        return chan == 14 ? 2484000 : chan < 14 ? (2407 + chan * 5) * 1000 : 0;
    case NL80211_BAND_5GHZ:
        return chan >= 182 && chan <= 196 ? (4000 + chan * 5) * 1000 : (5000 + chan * 5) * 1000;
    case NL80211_BAND_6GHZ:
        return chan == 2 ? 5935000 : chan <= 233 ? (5950 + chan * 5) * 1000 : 0;
    default:
        return 0;
    }
}

int ieee80211_freq_khz_to_channel(u32 freq)
{
    const u32 f = freq / 1000;
    if (f == 2484)
        return 14;
    if (f < 2484)
        return ((int)f - 2407) / 5;
    if (f >= 4910 && f <= 4980)
        return ((int)f - 4000) / 5;
    if (f < 5925)
        return ((int)f - 5000) / 5;
    if (f == 5935)
        return 2;
    if (f <= 45000)
        return ((int)f - 5950) / 5;
    return 0;
}

struct ieee80211_channel* ieee80211_get_channel_khz(struct wiphy* w, u32 freq)
{
    int b, i;
    for (b = 0; b < NUM_NL80211_BANDS; ++b) {
        struct ieee80211_supported_band* sb = w->bands[b];
        for (i = 0; sb && i < sb->n_channels; ++i)
            if (sb->channels[i].center_freq * 1000 + sb->channels[i].freq_offset == freq)
                return &sb->channels[i];
    }
    return 0;
}

void cfg80211_chandef_create(struct cfg80211_chan_def* c, struct ieee80211_channel* ch, enum nl80211_channel_type t)
{
    memset(c, 0, sizeof(*c));
    c->chan = ch;
    c->center_freq1 = ch ? ch->center_freq : 0;
    c->freq1_offset = ch ? ch->freq_offset : 0;
    switch (t) {
    case NL80211_CHAN_NO_HT:
        c->width = NL80211_CHAN_WIDTH_20_NOHT;
        break;
    case NL80211_CHAN_HT40PLUS:
        c->width = NL80211_CHAN_WIDTH_40;
        c->center_freq1 += 10;
        break;
    case NL80211_CHAN_HT40MINUS:
        c->width = NL80211_CHAN_WIDTH_40;
        c->center_freq1 -= 10;
        break;
    default:
        c->width = NL80211_CHAN_WIDTH_20;
        break;
    }
}

bool cfg80211_chandef_valid(const struct cfg80211_chan_def* c)
{
    return c && c->chan && c->center_freq1;
}

bool cfg80211_chandef_usable(struct wiphy* w, const struct cfg80211_chan_def* c, u32 prohibited)
{
    (void)w;
    return c && c->chan && !(c->chan->flags & (prohibited | IEEE80211_CHAN_DISABLED));
}

bool cfg80211_reg_can_beacon(struct wiphy* w, struct cfg80211_chan_def* c, enum nl80211_iftype t)
{
    (void)w, (void)t;
    return c && c->chan && !(c->chan->flags & IEEE80211_CHAN_DISABLED);
}

const struct wiphy_iftype_ext_capab* cfg80211_get_iftype_ext_capa(struct wiphy* w, enum nl80211_iftype t)
{
    (void)w, (void)t;
    return 0;
}

void cfg80211_nan_ulw_update(struct wireless_dev* wdev, const u8* ulw, size_t ulw_len, gfp_t gfp)
{
    (void)wdev, (void)ulw, (void)ulw_len, (void)gfp;
}

void cfg80211_next_nan_dw_notif(struct wireless_dev* wdev, struct ieee80211_channel* chan, gfp_t gfp)
{
    (void)wdev, (void)chan, (void)gfp;
}

/* a request as cfg80211 hands it to the driver, the DFS region from the regulatory database as wiphy_update_regulatory()
 * sets it (net/wireless/reg.c): wireless-regdb's db.txt (the table of rtw88_glue.c) */
static void regd(struct wiphy* w, const char* a, enum nl80211_reg_initiator by)
{
    static const char* const dfs[] = {"",   /* NL80211_DFS_FCC, ETSI, JP */
        "AEARASBBBFBMBNBRBSCACFCICNCOCRCUCXDMDOECFMGDGHGUHNHTJMKYLBMHMNMOMPMUMXMYNIPAPEPGPHPRPWPYRWSGSNSVTCTHTTTWUGUSUY"
        "VEVIVNVU",
        "ADAFAIALAMANATAUAWAZBABEBGBHBLBTBWBYCHCYCZDEDKEEEGESETFIFOFRGBGEGFGIGLGPGRHKHRHUIEILIMIQIRISITJOKEKHKNKWKZLCLI"
        "LKLSLTLULVMAMCMDMEMFMKMQMRMTMVMWNANGNLNONZOMPFPLPMPTQARERORSSASESISKSMSRSXSYTDTGTNTRTZUAUZVAVCWFWSYTZAZW",
        "BDBOBZCLDZJPKPKRNP"};
    struct regulatory_request r;
    const char* t;
    int i;
    if (!w->reg_notifier)
        return;
    memset(&r, 0, sizeof(r));
    r.initiator = by;
    r.alpha2[0] = a[0];
    r.alpha2[1] = a[1];
    r.country_ie_env = ENVIRON_ANY;
    for (i = 1; i < 4; ++i)
        for (t = dfs[i]; *t; t += 2)
            if (t[0] == a[0] && t[1] == a[1])
                r.dfs_region = (enum nl80211_dfs_regions)i;
    w->reg_notifier(w, &r);
}

int regulatory_hint(struct wiphy* w, const char* alpha2)
{
    (void)w;   /* a country heard from another access point (station mode): nbt_wifi's country stays */
    mt76k_log("country %c%c heard: ignored", alpha2[0], alpha2[1]);
    return 0;
}

int regulatory_set_wiphy_regd(struct wiphy* w, struct ieee80211_regdomain* rd)
{
    (void)w, (void)rd;   /* the firmware's rules (MT7921/MT7925 CLC): nbt_wifi's channel is set already */
    return 0;
}

/* ---- mac80211 ---- */

struct ieee80211_hw* ieee80211_alloc_hw_nm(size_t priv_len, const struct ieee80211_ops* ops, const char* name)
{
    const size_t a = ALIGN(sizeof(struct mt76k_hw), (size_t)64);
    struct mt76k_hw* b = (struct mt76k_hw*)calloc(1, a + priv_len);
    (void)name;
    if (!b)
        return 0;
    b->hw.wiphy = &b->wiphy;
    b->hw.priv = (char*)b + a;
    b->wiphy.retry_short = 7;   /* cfg80211's and mac80211's defaults */
    b->wiphy.retry_long = 4;
    b->wiphy.frag_threshold = (u32)-1;
    b->wiphy.rts_threshold = (u32)-1;
    b->hw.max_rates = 1;
    b->hw.max_rx_aggregation_subframes = 64;
    b->hw.max_tx_aggregation_subframes = 64;
    b->hw.conf.long_frame_max_tx_count = 4;
    b->hw.conf.short_frame_max_tx_count = 7;
    b->hw.uapsd_queues = 0xf;
    b->hw.uapsd_max_sp_len = 0;
    g.ops = ops;
    g.hw = &b->hw;
    return &b->hw;
}

void ieee80211_free_hw(struct ieee80211_hw* hw)
{
    if (hw == g.hw)
        g.hw = 0;
    free(hw);   /* the block's start */
}

struct ieee80211_hw* wiphy_to_ieee80211_hw(struct wiphy* w)
{
    return &container_of(w, struct mt76k_hw, wiphy)->hw;
}

int ieee80211_register_hw(struct ieee80211_hw* hw)
{
    int b, n = 0;
    for (b = 0; b < NUM_NL80211_BANDS; ++b)
        if (hw->wiphy->bands[b])
            n += hw->wiphy->bands[b]->n_channels;
    if (!n)
        return -EINVAL;
    g.registered = 1;
    hw->wiphy->registered = 1;
    mt76k_log("registered: %d channels, address %02x:%02x:%02x:%02x:%02x:%02x", n, hw->wiphy->perm_addr[0],
              hw->wiphy->perm_addr[1], hw->wiphy->perm_addr[2], hw->wiphy->perm_addr[3], hw->wiphy->perm_addr[4],
              hw->wiphy->perm_addr[5]);
    return 0;
}

void ieee80211_unregister_hw(struct ieee80211_hw* hw)
{
    hw->wiphy->registered = 0;
    g.registered = 0;
}

void ieee80211_queue_work(struct ieee80211_hw* hw, struct work_struct* work)
{
    (void)hw;
    mt76k_queue_work(work, 0, 0);
}

void ieee80211_queue_delayed_work(struct ieee80211_hw* hw, struct delayed_work* dwork, unsigned long delay)
{
    (void)hw;
    mt76k_queue_work(&dwork->work, delay, 0);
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
    const struct ieee80211_supported_band* sb = g.hw ? g.hw->wiphy->bands[g.band] : 0;
    unsigned at, k;
    int i;
    u32 r = 0;
    for (at = 0; sb && at + 2 <= n && at + 2 + p[at + 1] <= n; at += 2u + p[at + 1])
        for (k = 0; (p[at] == 1 || p[at] == 50) && k < p[at + 1]; ++k)
            for (i = 0; i < sb->n_bitrates && i < 32; ++i)
                if (sb->bitrates[i].bitrate == (p[at + 2 + k] & 0x7f) * 5 && (!basic || p[at + 2 + k] & 0x80))
                    r |= 1u << i;
    return r;
}

static struct sk_buff* beacon_skb(u16* tim_offset, u16* tim_length)
{
    struct sk_buff* s;
    const u8* tim;
    if (!g.beacon_n || !(s = dev_alloc_skb(256 + g.beacon_n + 64)))
        return 0;
    skb_reserve(s, 256);
    skb_put_data(s, g.beacon, g.beacon_n);
    tim = g.beacon_n > 36 ? find_ie(g.beacon + 36, g.beacon_n - 36, 5) : 0;
    if (tim_offset)   /* from the frame's start, as mac80211's */
        *tim_offset = tim ? (u16)(tim - g.beacon) : 0;
    if (tim_length)
        *tim_length = tim ? (u16)(tim[1] + 2) : 0;
    return s;
}

struct sk_buff* ieee80211_beacon_get_tim(struct ieee80211_hw* hw, struct ieee80211_vif* vif, u16* tim_offset,
                                         u16* tim_length, unsigned int link_id)
{
    (void)hw, (void)vif, (void)link_id;
    return beacon_skb(tim_offset, tim_length);
}

struct sk_buff* ieee80211_beacon_get_template(struct ieee80211_hw* hw, struct ieee80211_vif* vif,
                                              struct ieee80211_mutable_offsets* offs, unsigned int link_id)
{
    (void)hw, (void)vif, (void)link_id;
    if (offs)
        memset(offs, 0, sizeof(*offs));
    return beacon_skb(offs ? &offs->tim_offset : 0, offs ? &offs->tim_length : 0);
}

struct sk_buff* ieee80211_get_buffered_bc(struct ieee80211_hw* hw, struct ieee80211_vif* vif)
{
    (void)hw, (void)vif;   /* nbt_wifi sends group frames itself */
    return 0;
}

bool ieee80211_beacon_cntdwn_is_complete(struct ieee80211_vif* vif, unsigned int link_id)
{
    (void)vif, (void)link_id;
    return 0;
}

struct ieee80211_sta* ieee80211_find_sta(struct ieee80211_vif* vif, const u8* addr)
{
    (void)vif;
    return g.sta && ether_addr_equal(g.sta->addr, addr) ? g.sta : 0;
}

struct ieee80211_sta* ieee80211_find_sta_by_ifaddr(struct ieee80211_hw* hw, const u8* addr, const u8* localaddr)
{
    (void)hw;
    if (localaddr && (!g.vif || !ether_addr_equal(g.vif->addr, localaddr)))
        return 0;
    return ieee80211_find_sta(g.vif, addr);
}

void ieee80211_iterate_active_interfaces_atomic(struct ieee80211_hw* hw, u32 iter_flags,
                                                void (*iterator)(void* data, u8* mac, struct ieee80211_vif* vif),
                                                void* data)
{
    (void)hw, (void)iter_flags;
    if (g.vif && g.vif_added)
        iterator(data, g.vif->addr, g.vif);
}

void ieee80211_iterate_interfaces(struct ieee80211_hw* hw, u32 iter_flags,
                                  void (*iterator)(void* data, u8* mac, struct ieee80211_vif* vif), void* data)
{
    ieee80211_iterate_active_interfaces_atomic(hw, iter_flags, iterator, data);
}

struct ieee80211_vif* __ieee80211_iterate_interfaces(struct ieee80211_hw* hw, struct ieee80211_vif* prev, u32 iter_flags)
{
    (void)hw, (void)iter_flags;
    return !prev && g.vif && g.vif_added ? g.vif : 0;
}

void __ieee80211_schedule_txq(struct ieee80211_hw* hw, struct ieee80211_txq* txq, bool force)
{
    (void)hw, (void)txq, (void)force;   /* the TXQs stay empty: nothing to schedule */
}

void ieee80211_iterate_stations_atomic(struct ieee80211_hw* hw, void (*iterator)(void* data, struct ieee80211_sta* sta),
                                       void* data)
{
    (void)hw;
    if (g.sta)
        iterator(data, g.sta);
}

struct wireless_dev* ieee80211_vif_to_wdev(struct ieee80211_vif* vif)
{
    g.wdev.wiphy = g.hw ? g.hw->wiphy : 0;
    g.wdev.iftype = vif ? vif->type : NL80211_IFTYPE_AP;
    if (vif)
        memcpy(g.wdev.address, vif->addr, ETH_ALEN);
    return &g.wdev;
}

static unsigned lowest_basic(void)
{
    const u32 b = g.vif ? g.vif->bss_conf.basic_rates : 0;
    return b ? (unsigned)__builtin_ctz(b) : 0;
}

/* rates for a frame without the station's rate table (mt76's wcid rate): the lowest basic rate, as mac80211's
 * rate_control_send_low() for management and group frames; a station's data: its table */
void ieee80211_get_tx_rates(struct ieee80211_vif* vif, struct ieee80211_sta* sta, struct sk_buff* skb,
                            struct ieee80211_tx_rate* dest, int max_rates)
{
    const struct ieee80211_hdr* h = (const struct ieee80211_hdr*)skb->data;
    const struct ieee80211_sta_rates* r = sta ? sta->rates : 0;
    int i;
    (void)vif;
    for (i = 0; i < max_rates; ++i) {
        dest[i].idx = -1;
        dest[i].count = 0;
        dest[i].flags = 0;
    }
    if (max_rates < 1)
        return;
    if (r && skb->len >= 10 && ieee80211_is_data(h->frame_control) && !is_multicast_ether_addr(h->addr1)) {
        for (i = 0; i < max_rates && i < IEEE80211_TX_RATE_TABLE_SIZE && r->rate[i].idx >= 0; ++i) {
            dest[i].idx = r->rate[i].idx;
            dest[i].count = r->rate[i].count;
            dest[i].flags = r->rate[i].flags;
        }
        return;
    }
    dest[0].idx = (s8)lowest_basic();
    dest[0].count = skb->len >= 10 && is_multicast_ether_addr(h->addr1) ? 1 : 4;
}

void ieee80211_tx_status_ext(struct ieee80211_hw* hw, struct ieee80211_tx_status* status)
{
    (void)hw;
    if (!status->skb)
        return;
    if (status->free_list)
        list_add_tail(&status->skb->list, status->free_list);
    else
        mt76k_kfree_skb(status->skb);
}

void ieee80211_free_txskb(struct ieee80211_hw* hw, struct sk_buff* skb)
{
    (void)hw;
    mt76k_kfree_skb(skb);
}

/* frames from the air: to nbt_wifi (rx()), without the FCS (mt76 strips it: no RX_INCLUDES_FCS) */
void ieee80211_rx_list(struct ieee80211_hw* hw, struct ieee80211_link_sta* link_sta, struct sk_buff* skb,
                       struct list_head* list)
{
    const struct ieee80211_rx_status* st = IEEE80211_SKB_RXCB(skb);
    const u8* f = skb->data;
    struct frame* fr;
    (void)hw, (void)link_sta, (void)list;
    if (skb->len < 10 || skb->data_len || st->flag & (RX_FLAG_FAILED_FCS_CRC | RX_FLAG_ONLY_MONITOR | RX_FLAG_8023)) {
        mt76k_kfree_skb(skb);   /* mac80211 drops them too (802.3 frames: no decap offload is ever turned on) */
        return;
    }
    if (skb->len >= 28 && (f[0] == 0x00 || f[0] == 0x20)) {   /* (re)association request: rates for sta() */
        const unsigned at = f[0] ? 34 : 28;
        memcpy(g.peer, f + 10, ETH_ALEN);
        g.peer_rates = skb->len > at ? rates(f + at, skb->len - at, 0) : 0;
    }
    if (g.nframes >= NFRAMES) {
        if (!g.dropped++)
            mt76k_log("rx: nbt_wifi is not reading; frames dropped");
    } else if ((fr = (struct frame*)malloc(sizeof(*fr) + skb->len)) != 0) {
        fr->next = 0;
        fr->n = skb->len;
        memcpy(fr->f, skb->data, skb->len);
        if (g.ftail)
            g.ftail->next = fr;
        else
            g.fhead = fr;
        g.ftail = fr;
        ++g.nframes;
        wake();
    }
    mt76k_kfree_skb(skb);
}

/* mac80211's chanctx emulation for drivers without their own (MT76x0U, MT76x2U): the channel through config() */
int ieee80211_emulate_add_chanctx(struct ieee80211_hw* hw, struct ieee80211_chanctx_conf* ctx)
{
    hw->conf.chandef = ctx->def;
    hw->conf.radar_enabled = ctx->radar_enabled;
    return g.ops->config(hw, -1, IEEE80211_CONF_CHANGE_CHANNEL | IEEE80211_CONF_CHANGE_POWER);
}

void ieee80211_emulate_remove_chanctx(struct ieee80211_hw* hw, struct ieee80211_chanctx_conf* ctx)
{
    (void)hw, (void)ctx;
}

void ieee80211_emulate_change_chanctx(struct ieee80211_hw* hw, struct ieee80211_chanctx_conf* ctx, u32 changed)
{
    (void)changed;
    hw->conf.chandef = ctx->def;
    g.ops->config(hw, -1, IEEE80211_CONF_CHANGE_CHANNEL);
}

int ieee80211_emulate_switch_vif_chanctx(struct ieee80211_hw* hw, struct ieee80211_vif_chanctx_switch* vifs, int n_vifs,
                                         enum ieee80211_chanctx_switch_mode mode)
{
    (void)hw, (void)vifs, (void)n_vifs, (void)mode;
    return -EOPNOTSUPP;
}

/* the rest of mac80211's driver API: station-mode, scanning, NAN, aggregation and queue calls an access point with
 * nbt_wifi's frames never needs */
void ieee80211_beacon_loss(struct ieee80211_vif* vif) { (void)vif; }
void ieee80211_connection_loss(struct ieee80211_vif* vif) { (void)vif; }
void ieee80211_disconnect(struct ieee80211_vif* vif, bool reconnect) { (void)vif, (void)reconnect; }
void ieee80211_cqm_rssi_notify(struct ieee80211_vif* vif, enum nl80211_cqm_rssi_threshold_event rssi_event,
                               s32 rssi_level, gfp_t gfp)
{
    (void)vif, (void)rssi_event, (void)rssi_level, (void)gfp;
}
void ieee80211_chswitch_done(struct ieee80211_vif* vif, bool success, unsigned int link_id)
{
    (void)vif, (void)success, (void)link_id;
}
void ieee80211_csa_finish(struct ieee80211_vif* vif, unsigned int link_id) { (void)vif, (void)link_id; }
void ieee80211_radar_detected(struct ieee80211_hw* hw, struct ieee80211_chanctx_conf* chanctx_conf)
{
    (void)hw, (void)chanctx_conf;
    mt76k_log("radar detected (ignored: channel %u is not a DFS channel)",
              g.def.chan ? (unsigned)g.def.chan->hw_value : 0u);
}
void ieee80211_ready_on_channel(struct ieee80211_hw* hw) { (void)hw; }
void ieee80211_remain_on_channel_expired(struct ieee80211_hw* hw) { (void)hw; }
void ieee80211_scan_completed(struct ieee80211_hw* hw, struct cfg80211_scan_info* info) { (void)hw, (void)info; }
void ieee80211_sched_scan_results(struct ieee80211_hw* hw) { (void)hw; }
void ieee80211_send_bar(struct ieee80211_vif* vif, u8* ra, u16 tid, u16 ssn) { (void)vif, (void)ra, (void)tid, (void)ssn; }
void ieee80211_set_active_links_async(struct ieee80211_vif* vif, u16 active_links) { (void)vif, (void)active_links; }
void ieee80211_sta_eosp(struct ieee80211_sta* pubsta) { (void)pubsta; }
void ieee80211_sta_ps_transition(struct ieee80211_sta* sta, bool start) { (void)sta, (void)start; }
void ieee80211_sta_pspoll(struct ieee80211_sta* sta) { (void)sta; }
void ieee80211_sta_register_airtime(struct ieee80211_sta* pubsta, u8 tid, u32 tx_airtime, u32 rx_airtime)
{
    (void)pubsta, (void)tid, (void)tx_airtime, (void)rx_airtime;
}
void ieee80211_sta_uapsd_trigger(struct ieee80211_sta* sta, u8 tid) { (void)sta, (void)tid; }
int ieee80211_start_tx_ba_session(struct ieee80211_sta* sta, u16 tid, u16 timeout)
{
    (void)sta, (void)tid, (void)timeout;
    return -EOPNOTSUPP;   /* no A-MPDU sessions (nbt_wifi sets none up) */
}
void ieee80211_stop_tx_ba_cb_irqsafe(struct ieee80211_vif* vif, const u8* ra, u16 tid) { (void)vif, (void)ra, (void)tid; }
void ieee80211_stop_queues(struct ieee80211_hw* hw)
{
    static unsigned n;
    (void)hw;
    if (++n <= 20)   /* by USB only the start of mt7921_mac_reset_work() and mt7925_mac_reset_work() comes here */
        mt76k_log("the chip stopped answering and is started again (%u)", n);
}
void ieee80211_wake_queues(struct ieee80211_hw* hw) { (void)hw; }
struct ieee80211_txq* ieee80211_next_txq(struct ieee80211_hw* hw, u8 ac)
{
    (void)hw, (void)ac;   /* every frame comes through ops->tx(): the TXQs stay empty */
    return 0;
}
struct sk_buff* ieee80211_tx_dequeue(struct ieee80211_hw* hw, struct ieee80211_txq* txq)
{
    (void)hw, (void)txq;
    return 0;
}
void ieee80211_txq_schedule_start(struct ieee80211_hw* hw, u8 ac) { (void)hw, (void)ac; }
u32 ieee80211_txq_aql_pending(struct ieee80211_hw* hw, struct ieee80211_txq* txq)
{
    (void)hw, (void)txq;
    return 0;
}
bool ieee80211_tx_prepare_skb(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct sk_buff* skb, int band,
                              struct ieee80211_sta** sta)
{
    (void)hw, (void)vif, (void)skb, (void)band;
    if (sta)
        *sta = 0;
    return 0;
}
u32 ieee80211_calc_rx_airtime(struct ieee80211_hw* hw, struct ieee80211_rx_status* status, int len)
{
    (void)hw, (void)status, (void)len;
    return 0;
}
u32 ieee80211_calc_tx_airtime(struct ieee80211_hw* hw, struct ieee80211_tx_info* info, int len)
{
    (void)hw, (void)info, (void)len;
    return 0;
}
void ieee80211_get_key_rx_seq(struct ieee80211_key_conf* keyconf, int tid, struct ieee80211_key_seq* seq)
{
    (void)keyconf, (void)tid;
    memset(seq, 0, sizeof(*seq));
}
struct sk_buff* ieee80211_nullfunc_get(struct ieee80211_hw* hw, struct ieee80211_vif* vif, int link_id, bool qos_ok)
{
    (void)hw, (void)vif, (void)link_id, (void)qos_ok;
    return 0;
}
struct sk_buff* ieee80211_probereq_get(struct ieee80211_hw* hw, const u8* src_addr, const u8* ssid, size_t ssid_len,
                                       size_t tailroom)
{
    (void)hw, (void)src_addr, (void)ssid, (void)ssid_len, (void)tailroom;
    return 0;
}
bool ieee80211_vif_nan_started(struct ieee80211_vif* vif)
{
    (void)vif;
    return 0;
}
void ieee80211_nan_cluster_joined(struct ieee80211_vif* vif, const u8* cluster_id, bool new_cluster, gfp_t gfp)
{
    (void)vif, (void)cluster_id, (void)new_cluster, (void)gfp;
}
void ieee80211_nan_sched_update_done(struct ieee80211_vif* vif) { (void)vif; }

/* files left out: debugfs, PCIe/MMIO and DMA (USB only) */
void mt76_put_txwi(struct mt76_dev* dev, struct mt76_txwi_cache* t) { (void)dev, (void)t; }
void mt76_set_irq_mask(struct mt76_dev* dev, u32 addr, u32 clear, u32 set) { (void)dev, (void)addr, (void)clear, (void)set; }
void mt76x02_init_debugfs(struct mt76x02_dev* dev) { (void)dev; }
void mt76x02_wdt_work(struct work_struct* work) { (void)work; }
int mt7921_init_debugfs(struct mt792x_dev* dev)
{
    (void)dev;
    return 0;
}
int mt7925_init_debugfs(struct mt792x_dev* dev)
{
    (void)dev;
    return 0;
}
int mt792x_wpdma_reinit_cond(struct mt792x_dev* dev)
{
    (void)dev;
    return 0;
}

/* ---- nbt_wifi's access point (wifi_drv.h), driven as mac80211 drives it for hostapd ---- */

static const u8 tid_ac[8] = {IEEE80211_AC_BE, IEEE80211_AC_BK, IEEE80211_AC_BK, IEEE80211_AC_BE,   /* 802.1D */
                             IEEE80211_AC_VI, IEEE80211_AC_VI, IEEE80211_AC_VO, IEEE80211_AC_VO};

static struct ieee80211_txq* new_txq(struct ieee80211_vif* vif, struct ieee80211_sta* sta, u8 tid)
{
    struct ieee80211_txq* q = (struct ieee80211_txq*)calloc(1, sizeof(*q) + (size_t)g.hw->txq_data_size);
    if (q) {
        q->vif = vif;
        q->sta = sta;
        q->tid = tid;
        q->ac = sta ? tid_ac[tid & 7] : IEEE80211_AC_BE;
    }
    return q;
}

/* BSS changes: bss_info_changed, else (MT7925) vif_cfg_changed for the interface's part and link_info_changed */
static void bss_changed(u64 changed)
{
    const u64 cfg = BSS_CHANGED_ASSOC | BSS_CHANGED_ARP_FILTER | BSS_CHANGED_PS | BSS_CHANGED_IDLE | BSS_CHANGED_SSID;
    if (g.ops->bss_info_changed) {
        g.ops->bss_info_changed(g.hw, g.vif, &g.vif->bss_conf, changed);
        return;
    }
    if (g.ops->vif_cfg_changed && (changed & cfg))
        g.ops->vif_cfg_changed(g.hw, g.vif, changed & cfg);
    if (g.ops->link_info_changed && (changed & ~cfg))
        g.ops->link_info_changed(g.hw, g.vif, &g.vif->bss_conf, changed & ~cfg);
}

static struct usb_driver* chip_driver(int chip)   /* wifi_ids.h's numbers */
{
    switch (chip) {
    case 10:
        return mt76k_mt76x0_driver;    /* MT7610U */
    case 11:
        return mt76k_mt76x2u_driver;   /* MT7612U */
    case 12:
        return mt76k_mt7921u_driver;   /* MT7921AU */
    case 13:
        return mt76k_mt7925u_driver;   /* MT7925U */
    default:
        return 0;
    }
}

static const struct usb_device_id* id_entry(const struct usb_driver* d, unsigned vendor, unsigned product)
{
    const struct usb_device_id* t;
    for (t = d->id_table; t->match_flags || t->idVendor || t->idProduct; ++t)
        if (t->idVendor == vendor && (!(t->match_flags & USB_DEVICE_ID_MATCH_PRODUCT) || t->idProduct == product))
            return t;
    return 0;
}

/* the stick's interface as the USB core gives it to a driver: its bulk endpoints in descriptor order (wusb_ep) */
static void fake_usb(struct wusb* u, const struct wusb_id* id)
{
    unsigned i, n = 0;
    memset(g.in_idx, -1, sizeof(g.in_idx));
    memset(g.out_idx, -1, sizeof(g.out_idx));
    for (i = 0; i < wusb_nin(u) && i < NIN && n < ARRAY_SIZE(g.ep); ++i, ++n) {
        const unsigned a = wusb_ep(u, 1, i);
        g.ep[n].desc.bLength = 7;
        g.ep[n].desc.bDescriptorType = 5;
        g.ep[n].desc.bEndpointAddress = (u8)(USB_DIR_IN | (a & 15));
        g.ep[n].desc.bmAttributes = USB_ENDPOINT_XFER_BULK;
        g.ep[n].desc.wMaxPacketSize = cpu_to_le16(512);
        g.in_idx[a & 15] = (signed char)i;
    }
    for (i = 0; i < wusb_nout(u) && n < ARRAY_SIZE(g.ep); ++i, ++n) {
        const unsigned a = wusb_ep(u, 0, i);
        g.ep[n].desc.bLength = 7;
        g.ep[n].desc.bDescriptorType = 5;
        g.ep[n].desc.bEndpointAddress = (u8)(a & 15);
        g.ep[n].desc.bmAttributes = USB_ENDPOINT_XFER_BULK;
        g.ep[n].desc.wMaxPacketSize = cpu_to_le16(512);
        g.out_idx[a & 15] = (signed char)i;
    }
    g.alt.desc.bLength = 9;
    g.alt.desc.bDescriptorType = 4;
    g.alt.desc.bNumEndpoints = (u8)n;
    g.alt.desc.bInterfaceClass = 0xff;
    g.alt.desc.bInterfaceSubClass = 0xff;
    g.alt.desc.bInterfaceProtocol = 0xff;
    g.alt.endpoint = g.ep;
    g.bus.sg_tablesize = 0;   /* no scatter-gather (mt76u_check_sg) */
    g.bus.no_sg_constraint = 0;
    g.udev.bus = &g.bus;
    g.udev.speed = USB_SPEED_HIGH;   /* the car's port: USB 2 */
    g.udev.ep0_maxpacket = 64;
    g.udev.wu = u;
    g.udev.descriptor.idVendor = cpu_to_le16((u16)id->vendor);
    g.udev.descriptor.idProduct = cpu_to_le16((u16)id->product);
    g.udev.descriptor.bMaxPacketSize0 = 64;
    g.intf.altsetting = &g.alt;
    g.intf.cur_altsetting = &g.alt;
    g.intf.num_altsetting = 1;
    g.intf.udev = &g.udev;
}

static int start(struct wusb* u, int chip, const struct wifi_fw* fw, unsigned nfw, unsigned channel, const char* country,
                 unsigned char mac[6])
{
    /* the access point's own EDCA as hostapd's tx_queue_data0..3 defaults (aifs, cw_min, cw_max, TXOP in 32 us), in
     * mac80211's queue order VO VI BE BK; the beacon's WMM element is the stations' */
    static const u16 edca[4][4] = {{1, 3, 7, 47}, {1, 7, 15, 94}, {3, 15, 63, 0}, {7, 15, 1023, 0}};
    const struct wusb_id* id = wusb_present();
    const struct usb_device_id* t = 0;
    struct ieee80211_supported_band* sb = 0;
    struct ent e;
    unsigned i;
    int rc = 0;
    long long t0;
    enter(&e);
    memset(&g, 0, sizeof(g));
    g.inside = 1;
    g.u = u;
    g.fw = fw;
    g.nfw = nfw;
    g.band = channel > 14 ? NL80211_BAND_5GHZ : NL80211_BAND_2GHZ;
    g.drv = chip_driver(chip);
    if (!g.drv || !id || !(t = id_entry(g.drv, id->vendor, id->product))) {
        mt76k_log("chip %d, stick %04x:%04x: not in mt76's tables", chip, id ? id->vendor : 0u, id ? id->product : 0u);
        rc = -ENODEV;
    }
    if (!rc) {
        fake_usb(u, id);
        for (i = 0; i < wusb_nin(u) && i < NIN; ++i)
            if (!pthread_create(&g.rd[i], 0, reader, (void*)(uintptr_t)i))
                g.nrd = i + 1;
            else
                break;
        if (g.nrd != wusb_nin(u) && g.nrd < NIN)
            rc = -EAGAIN;
    }
    if (!rc) {   /* the chip's own probe: power on, firmware, registration (MT7921AU/MT7925U: in a work, next) */
        mt76k_log("%s (%04x:%04x): probing, %u bulk-in and %u bulk-out pipes", g.drv->name, id->vendor, id->product,
                  wusb_nin(u), wusb_nout(u));
        rc = g.drv->probe(&g.intf, t);
        g.probed = !rc;
    }
    for (t0 = now_ms(); !rc && now_ms() - t0 < 30000;) {   /* the registration done, no work running */
        if (g.gone)
            rc = -ENODEV;
        else if (g.registered && !g.running && !run_works())
            break;
        else if (!run_works()) {
            if (!g.registered && !g.works && !g.running) {
                mt76k_log("the driver gave up before registering");
                rc = -EIO;
            } else
                wait_cv(next_due());
        }
    }
    if (!rc && !g.registered)
        rc = -ETIMEDOUT;
    if (!rc) {   /* the channel: HT40 (36+40, 5190 MHz centre) on channel 36, else HT20 */
        sb = g.hw->wiphy->bands[g.band];
        for (i = 0; sb && i < (unsigned)sb->n_channels && sb->channels[i].hw_value != channel; ++i)
            ;
        if (!sb || i == (unsigned)sb->n_channels || sb->channels[i].flags & IEEE80211_CHAN_DISABLED) {
            mt76k_log("channel %u: not offered by this stick", channel);
            rc = -EINVAL;
        }
    }
    if (!rc) {
        const int ht40 = channel == 36 && sb->ht_cap.ht_supported && (sb->ht_cap.cap & IEEE80211_HT_CAP_SUP_WIDTH_20_40);
        cfg80211_chandef_create(&g.def, &sb->channels[i], ht40 ? NL80211_CHAN_HT40PLUS : NL80211_CHAN_HT20);
        g.hw->conf.chandef = g.def;
        /* 20 dBm (100 mW): within every country's limit on these channels; the EEPROM's limits come below it */
        g.hw->conf.power_level = sb->channels[i].max_power > 0 && sb->channels[i].max_power < 20 ? sb->channels[i].max_power
                                                                                                 : 20;
        rc = g.ops->start(g.hw);
        g.started = !rc;
        if (rc)
            mt76k_log("start: %d", rc);
    }
    if (!rc) {   /* the country as "iw reg set" gives it (MT7921AU/MT7925U); MT76x0U/MT76x2U: their EEPROM's limits */
        if (g.hw->wiphy->reg_notifier && country && country[0] && country[1])
            regd(g.hw->wiphy, country, NL80211_REGDOM_SET_BY_USER);
        g.vif = (struct ieee80211_vif*)calloc(1, sizeof(*g.vif) + (size_t)g.hw->vif_data_size);
        rc = g.vif ? 0 : -ENOMEM;
    }
    if (!rc) {
        struct ieee80211_vif* v = g.vif;
        v->type = NL80211_IFTYPE_AP;
        memcpy(v->addr, g.hw->wiphy->perm_addr, ETH_ALEN);
        if (is_zero_ether_addr(v->addr))
            memcpy(v->addr, ((struct mt76_dev*)g.hw->priv)->phy.macaddr, ETH_ALEN);
        v->addr_valid = 1;
        v->bss_conf.vif = v;
        v->bss_conf.bssid = v->addr;   /* an access point's (mac80211's ieee80211_setup_sdata) */
        memcpy(v->bss_conf.addr, v->addr, ETH_ALEN);
        v->bss_conf.chanreq.oper = g.def;
        v->bss_conf.txpower = g.hw->conf.power_level;
        v->link_conf[0] = &v->bss_conf;
        for (i = 0; i < IEEE80211_NUM_ACS; ++i)
            v->hw_queue[i] = (u8)i;
        v->txq = new_txq(v, 0, 0);
        rc = v->txq ? g.ops->add_interface(g.hw, v) : -ENOMEM;
        g.vif_added = !rc;
        if (rc)
            mt76k_log("add_interface: %d", rc);
    }
    if (!rc) {
        unsigned total = FIF_ALLMULTI | FIF_PROBE_REQ;
        if (g.ops->configure_filter)
            g.ops->configure_filter(g.hw, total, &total, 0);
        for (i = 0; i < 4 && g.ops->conf_tx; ++i) {
            struct ieee80211_tx_queue_params q;
            memset(&q, 0, sizeof(q));
            q.aifs = (u8)edca[i][0];
            q.cw_min = edca[i][1];
            q.cw_max = edca[i][2];
            q.txop = edca[i][3];
            g.ops->conf_tx(g.hw, g.vif, 0, (u16)i, &q);
        }
        g.ctx = (struct ieee80211_chanctx_conf*)calloc(1, sizeof(*g.ctx) + (size_t)g.hw->chanctx_data_size);
        rc = g.ctx ? 0 : -ENOMEM;
    }
    if (!rc) {   /* the channel context, as ieee80211_link_use_channel() makes it */
        g.ctx->def = g.ctx->min_def = g.ctx->ap = g.def;
        g.ctx->rx_chains_static = g.ctx->rx_chains_dynamic = 1;
        rc = g.ops->add_chanctx ? g.ops->add_chanctx(g.hw, g.ctx) : 0;
        g.ctx_added = !rc;
        if (!rc && g.ops->assign_vif_chanctx) {
            rc = g.ops->assign_vif_chanctx(g.hw, g.vif, &g.vif->bss_conf, g.ctx);
            g.ctx_assigned = !rc;
        }
        if (!rc)
            g.vif->bss_conf.chanctx_conf = g.ctx;
        else
            mt76k_log("channel %u: %d", channel, rc);
    }
    if (!rc) {
        memcpy(mac, g.vif->addr, ETH_ALEN);
        mt76k_log("channel %u, %s, %d dBm", channel, g.def.width == NL80211_CHAN_WIDTH_40 ? "HT40 (5190 MHz)" : "HT20",
                  g.hw->conf.power_level);
    }
    run_works();
    if (!rc && g.gone)
        rc = -ENODEV;
    leave(&e);
    return rc;
}

static int beacon(const unsigned char* b, unsigned n)
{
    struct ieee80211_bss_conf* bc;
    struct ent e;
    int rc = -1;
    enter(&e);
    if (g.vif_added && !g.gone && n >= 36 && n <= sizeof(g.beacon)) {
        memcpy(g.beacon, b, n);
        g.beacon_n = n;
        bc = &g.vif->bss_conf;
        if (!g.ap) {   /* as ieee80211_start_ap(), the rest from the beacon itself */
            const u8* tim = find_ie(b + 36, n - 36, 5);
            const u8* ssid = find_ie(b + 36, n - 36, 0);
            int err;
            bc->beacon_int = get_unaligned_le16(b + 32);
            bc->dtim_period = tim && tim[1] >= 2 ? tim[3] : 1;
            bc->basic_rates = rates(b + 36, n - 36, 1);
            bc->use_short_slot = g.band == NL80211_BAND_5GHZ || (get_unaligned_le16(b + 34) & 0x0400);
            bc->use_short_preamble = g.band == NL80211_BAND_2GHZ && (get_unaligned_le16(b + 34) & 0x0020);
            bc->qos = 1;
            bc->enable_beacon = 1;
            if (ssid && ssid[1] <= IEEE80211_MAX_SSID_LEN) {
                memcpy(g.vif->cfg.ssid, ssid + 2, ssid[1]);
                g.vif->cfg.ssid_len = ssid[1];
            }
            err = g.ops->start_ap ? g.ops->start_ap(g.hw, g.vif, bc) : 0;
            if (err)
                mt76k_log("start_ap: %d", err);
            bss_changed(BSS_CHANGED_BSSID | BSS_CHANGED_BEACON_INT | BSS_CHANGED_BEACON | BSS_CHANGED_BEACON_ENABLED |
                        BSS_CHANGED_BASIC_RATES | BSS_CHANGED_ERP_SLOT | BSS_CHANGED_ERP_PREAMBLE |
                        BSS_CHANGED_ERP_CTS_PROT | BSS_CHANGED_HT | BSS_CHANGED_QOS | BSS_CHANGED_SSID |
                        BSS_CHANGED_TXPOWER);
            g.ap = !err;
        } else   /* a new TIM: MT7921AU/MT7925U take it again (beacon offload); MT76x0U/MT76x2U read it each TBTT */
            bss_changed(BSS_CHANGED_BEACON);
        run_works();
        rc = g.ap && !g.gone ? 0 : -1;
    }
    leave(&e);
    return rc;
}

static int tx(const unsigned char* f, unsigned n)
{
    struct ieee80211_tx_control c;
    struct ieee80211_tx_info* info;
    struct sk_buff* s;
    struct ent e;
    int rc = -1;
    enter(&e);
    if (g.vif_added && !g.gone && n >= 24 && n <= 4000 &&
        (s = dev_alloc_skb((unsigned)g.hw->extra_tx_headroom + n + 64)) != 0) {
        const int data = (f[0] & 0x0c) == 0x08, qos = (f[0] & 0x8c) == 0x88, mcast = f[4] & 1;
        const unsigned tid = qos && n >= 26 ? f[24] & 7u : data ? 0u : 7u;
        int i;
        skb_reserve(s, (int)g.hw->extra_tx_headroom);
        skb_put_data(s, f, n);
        info = IEEE80211_SKB_CB(s);
        memset(info, 0, sizeof(*info));
        info->control.vif = g.vif;
        info->band = g.band;
        for (i = 0; i < IEEE80211_TX_MAX_RATES; ++i)
            info->control.rates[i].idx = -1;
        if (!data || mcast) {   /* as rate_control_send_low(): the lowest basic rate */
            info->control.rates[0].idx = (s8)lowest_basic();
            info->control.rates[0].count = mcast ? 1 : 4;
        }
        if (mcast)
            info->flags |= IEEE80211_TX_CTL_NO_ACK;
        if (!qos || mcast)   /* as ieee80211_tx_h_sequence(): the hardware numbers them */
            info->flags |= IEEE80211_TX_CTL_ASSIGN_SEQ;
        s->priority = tid;
        s->queue_mapping = data ? tid_ac[tid] : IEEE80211_AC_VO;
        memset(&c, 0, sizeof(c));
        c.sta = mcast ? 0 : ieee80211_find_sta(g.vif, f + 4);
        g.ops->tx(g.hw, &c, s);
        run_works();   /* mt76's tx worker: out on its bulk-out pipe now */
        rc = g.gone ? -1 : 0;
    }
    leave(&e);
    return rc;
}

static void sta_free(struct ieee80211_sta* sta)
{
    int i;
    for (i = 0; i < IEEE80211_NUM_TIDS; ++i)
        mt76k_kfree_later(sta->txq[i]);
    mt76k_kfree_later(sta->rates);
    mt76k_kfree_later(sta);
}

/* mac80211's station states, one step at a time */
static int sta_go(enum ieee80211_sta_state to)
{
    int rc = 0;
    while (!rc && g.sta && g.sta_state != to) {
        const enum ieee80211_sta_state from = g.sta_state;
        const enum ieee80211_sta_state next = to > from ? from + 1 : from - 1;
        if (next == IEEE80211_STA_NOTEXIST && g.ops->sta_pre_rcu_remove)
            g.ops->sta_pre_rcu_remove(g.hw, g.vif, g.sta);
        rc = g.ops->sta_state(g.hw, g.vif, g.sta, from, next);
        if (rc && next < from)
            rc = 0;   /* going down cannot fail in mac80211 */
        if (rc)
            mt76k_log("station state %d -> %d: %d", (int)from, (int)next, rc);
        else
            g.sta_state = next;
    }
    return rc;
}

/* the station's rate table (MT76x0U/MT76x2U: the hardware's rate is its first entry; it falls back by itself on
 * retries): its best HT rate (MCS 7, MCS 15 with two streams on both sides), else its best legacy rate */
static struct ieee80211_sta_rates* sta_rates(const struct ap_sta* s, u32 supp)
{
    const struct ieee80211_supported_band* sb = g.hw->wiphy->bands[g.band];
    struct ieee80211_sta_rates* r = (struct ieee80211_sta_rates*)calloc(1, sizeof(*r));
    int i;
    if (!r)
        return 0;
    for (i = 0; i < IEEE80211_TX_RATE_TABLE_SIZE; ++i)
        r->rate[i].idx = -1;
    if (s->ht && sb->ht_cap.ht_supported) {
        const int two = s->ht2ss && sb->ht_cap.mcs.rx_mask[1];
        const int bw40 = s->ht40 && g.def.width == NL80211_CHAN_WIDTH_40;
        const u16 fl = (u16)(IEEE80211_TX_RC_MCS | (bw40 ? IEEE80211_TX_RC_40_MHZ_WIDTH : 0) |
                             ((bw40 ? s->sgi40 && (sb->ht_cap.cap & IEEE80211_HT_CAP_SGI_40)
                                    : s->sgi20 && (sb->ht_cap.cap & IEEE80211_HT_CAP_SGI_20))
                                  ? IEEE80211_TX_RC_SHORT_GI
                                  : 0));
        r->rate[0].idx = (s8)(two ? 15 : 7);
        r->rate[0].count = 2;
        r->rate[0].flags = fl;
        r->rate[1].idx = (s8)(two ? 12 : 4);
        r->rate[1].count = 2;
        r->rate[1].flags = fl;
        r->rate[2].idx = 0;
        r->rate[2].count = 4;
        r->rate[2].flags = IEEE80211_TX_RC_MCS;
    } else {
        r->rate[0].idx = (s8)(supp ? 31 - __builtin_clz(supp) : 0);
        r->rate[0].count = 4;
        r->rate[1].idx = (s8)lowest_basic();
        r->rate[1].count = 4;
    }
    return r;
}

static void sta(const struct ap_sta* s, int joined)
{
    struct ieee80211_sta* st;
    struct ent e;
    enter(&e);
    if (g.sta) {   /* left, or associated again: removed first */
        st = g.sta;
        sta_go(IEEE80211_STA_NOTEXIST);
        g.sta = 0;
        sta_free(st);
    }
    if (joined && g.vif_added && !g.gone &&
        (st = (struct ieee80211_sta*)calloc(1, sizeof(*st) + (size_t)g.hw->sta_data_size)) != 0) {
        const struct ieee80211_supported_band* sb = g.hw->wiphy->bands[g.band];
        const u32 all = sb && sb->n_bitrates < 32 ? (1u << sb->n_bitrates) - 1 : ~0u;
        const u32 supp = ether_addr_equal(g.peer, s->mac) && g.peer_rates ? g.peer_rates : all;
        int i, ok = 1;
        memcpy(st->addr, s->mac, ETH_ALEN);
        st->aid = (u16)s->aid;
        st->wme = (bool)!!s->qos;
        st->max_rx_aggregation_subframes = 64;
        st->deflink.sta = st;
        memcpy(st->deflink.addr, s->mac, ETH_ALEN);
        st->link[0] = &st->deflink;
        st->deflink.supp_rates[g.band] = supp;
        st->deflink.smps_mode = IEEE80211_SMPS_OFF;
        st->deflink.rx_nss = s->ht && s->ht2ss ? 2 : 1;
        st->deflink.bandwidth = s->ht && s->ht40 && g.def.width == NL80211_CHAN_WIDTH_40 ? IEEE80211_STA_RX_BW_40
                                                                                        : IEEE80211_STA_RX_BW_20;
        st->deflink.agg.max_amsdu_len = 3839;
        st->deflink.agg.max_rc_amsdu_len = 3839;
        if (s->ht) {   /* HT 20/40 MHz, 1x1 or 2x2 MIMO */
            st->deflink.ht_cap.ht_supported = 1;
            st->deflink.ht_cap.cap = (u16)((s->sgi20 ? IEEE80211_HT_CAP_SGI_20 : 0) |
                                           (s->ht40 ? IEEE80211_HT_CAP_SUP_WIDTH_20_40 : 0) |
                                           (s->sgi40 ? IEEE80211_HT_CAP_SGI_40 : 0) | IEEE80211_HT_CAP_SM_PS);
            st->deflink.ht_cap.mcs.rx_mask[0] = 0xff;
            if (s->ht2ss)
                st->deflink.ht_cap.mcs.rx_mask[1] = 0xff;
        }
        for (i = 0; i < IEEE80211_NUM_TIDS; ++i)
            if (!(st->txq[i] = new_txq(g.vif, st, (u8)i)))
                ok = 0;
        st->rates = ok ? sta_rates(s, supp) : 0;
        g.sta = st;
        g.sta_state = IEEE80211_STA_NOTEXIST;
        if (!ok || !st->rates || sta_go(IEEE80211_STA_NONE)) {   /* sta_add refused it */
            g.sta = 0;
            sta_free(st);
        } else {   /* up to authorized at once: nbt_wifi does the handshake, the chip holds no key */
            sta_go(IEEE80211_STA_ASSOC);
            if (g.ops->sta_rate_tbl_update)   /* rate_control_rate_init() */
                g.ops->sta_rate_tbl_update(g.hw, g.vif, st);
            sta_go(IEEE80211_STA_AUTHORIZED);
        }
    }
    run_works();
    leave(&e);
}

static int rx(void (*frame)(const unsigned char* f, unsigned n))
{
    struct frame* q;
    struct ent e;
    int k = 0, gone;
    enter(&e);
    if (!g.hw) {
        gone = g.gone;
        leave(&e);
        usleep(100000);
        return gone ? -1 : 0;
    }
    run_works();
    if (!g.fhead && !g.gone) {   /* until a frame comes or a work is due (at most 500 ms) */
        wait_cv(next_due());
        run_works();
    }
    q = g.fhead;
    g.fhead = g.ftail = 0;
    g.nframes = 0;
    gone = g.gone;
    leave(&e);
    while (q) {
        struct frame* n = q->next;
        frame(q->f, q->n);
        free(q);
        q = n;
        ++k;
    }
    return gone ? -1 : k;
}

static void stop(void)
{
    struct ent e;
    unsigned i;
    long long t0;
    enter(&e);
    for (t0 = now_ms(); g.inside > 1 && now_ms() - t0 < 2000;)   /* the other callers out first */
        wait_cv(50);
    if (g.hw && g.probed) {   /* as mac80211 takes an access point down, then the stick unplugged */
        if (g.sta) {
            struct ieee80211_sta* st = g.sta;
            sta_go(IEEE80211_STA_NOTEXIST);
            g.sta = 0;
            sta_free(st);
        }
        if (g.ap) {
            g.vif->bss_conf.enable_beacon = 0;
            bss_changed(BSS_CHANGED_BEACON_ENABLED);
            if (g.ops->stop_ap)
                g.ops->stop_ap(g.hw, g.vif, &g.vif->bss_conf);
            g.ap = 0;
        }
        if (g.ctx_assigned && g.ops->unassign_vif_chanctx)
            g.ops->unassign_vif_chanctx(g.hw, g.vif, &g.vif->bss_conf, g.ctx);
        if (g.ctx_added && g.ops->remove_chanctx)
            g.ops->remove_chanctx(g.hw, g.ctx);
        if (g.vif_added)
            g.ops->remove_interface(g.hw, g.vif);
        g.vif_added = g.ctx_added = g.ctx_assigned = 0;
        if (g.started)
            g.ops->stop(g.hw, false);
        g.started = 0;
        g.drv->disconnect(&g.intf);   /* frees the device (mt76_free_device) */
        g.probed = 0;
    }
    g.quit = 1;
    wake();
    for (i = 0; i < g.nrd; ++i) {   /* the readers: out of their transfer within 100 ms */
        int rel;
        struct ent* was = let_go(&rel);
        pthread_join(g.rd[i], 0);
        take(was, rel);
    }
    g.nrd = 0;
    g.inside = 1;
    rcu_flush();
    for (i = 0; i < g.ndevm; ++i)
        free(g.devm[i]);
    free(g.devm);
    while (g.fhead) {
        struct frame* n = g.fhead->next;
        free(g.fhead);
        g.fhead = n;
    }
    if (g.vif)
        free(g.vif->txq);
    free(g.vif);
    free(g.ctx);
    memset(&g, 0, sizeof(g));   /* the works still queued went with mt76's memory */
    g.inside = 1;
    leave(&e);
}

const struct wifi_drv mt76_drv = {"mt76", start, beacon, tx, sta, rx, stop};
