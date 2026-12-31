/* nbt_wifi: the USB Wi-Fi stick (wifi_usb.h), with QNX usbdi as nbt_carplay's cp_usb.c uses it.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 *
 * The stick is one configuration, interface 0 (a stick with Bluetooth too, as the Archer T2UB Nano: a later one, the first
 * whose class is "vendor specific"; wifi_face()): a bulk-in pipe (received frames, firmware reports), two or three
 * bulk-out pipes (FreeBSD's rtwn_usb_setup_endpoints: the first for management frames and beacons, the last for data)
 * and maybe an interrupt pipe (not used). Its registers are reached with vendor request 0x05 on the default pipe
 * (wValue = the address; rtwn_usb_reg.c), up to 10 tries of 250 ms each as FreeBSD's rtwn_do_request().
 *
 * As in cp_usb.c (the head unit restarted, car 2026-11-26: io-usb kept the timer of a transfer it had already freed):
 * bulk transfers go to the USB stack WITHOUT a time limit and the waiting is done here; a read that brings nothing
 * stays with the stack for the next call; a write that does not finish is aborted; wusb_close() ends every transfer
 * still with the stack before it detaches. Control transfers are synchronous (they are over when usbd_io returns).
 *
 * The stick is read all the time (valinet/nbt-aacp 50397347): when a read is over, the next one goes to the stack at once,
 * into a second buffer, before anybody looks at what came. Until then the next read had to wait until every frame of the
 * last one was decrypted and handed on, and the stick had to keep what it received meanwhile.
 */
#include <sys/usbdi.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "wifi_usb.h"

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));   /* nbt_wifi.c */

/* failures in a row on one way to the stick: the first and the last (ms), how many */
struct trouble {
    unsigned first, last, n;
};

struct pipe {
    struct usbd_pipe* pipe;
    struct usbd_urb* urb;
    unsigned char* buf;
    unsigned char* next;   /* a pipe in: the buffer of the next read */
    unsigned size;
    int in;
    pthread_mutex_t xm;   /* one caller at a time on this pipe */
    pthread_mutex_t m;
    pthread_cond_t c;
    int done, pending;
    unsigned status, actual;
    struct trouble t;     /* a pipe out: with xm */
};

struct wusb {
    struct usbd_device* dev;
    usbd_device_instance_t inst;
    struct usbd_pipe* ctrl;
    struct usbd_urb* curb;
    unsigned char* cbuf;
    pthread_mutex_t cm;
    struct pipe in, more_in[3], out[8];   /* in: the first bulk-in pipe, more_in: the others (mt76: MCU answers) */
    unsigned nout, nin;
    unsigned char ep_in[4], ep_out[8];
    volatile int gone;
    volatile int wedged;
    volatile int hung;             /* no answer any more: nothing is asked of it again */
    struct trouble t;              /* the control pipe: with cm */
    volatile unsigned ctrl_ok, out_ok;   /* when it last answered a request, and took something on any pipe out (ms) */
};

static struct usbd_connection* g_conn;
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static usbd_device_instance_t g_inst[16];
static int g_have[16];
static struct wusb* volatile g_open;

/* A stick that hangs is still plugged in: only its silence tells. Slow moments, a phone out of range or one lost transfer
 * must not count as that: nothing at all may have worked for HUNG_MS, in at least HUNG_FAILS tries, none of them HUNG_GAP ms
 * after the one before. (A transfer to a chip that works waits for the frames before it: parts of a second, also when no
 * phone acknowledges them.) While the program ends less is enough: what is left to do is to switch the radio off, and aa.sh
 * waits 10 s. */
#define HUNG_MS 10000u
#define HUNG_FAILS 5u
#define HUNG_GAP 30000u
#define HUNG_STOP_MS 1000u
#define HUNG_STOP_FAILS 3u
static volatile int g_stopping;

static unsigned now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned)t.tv_sec * 1000u + (unsigned)(t.tv_nsec / 1000000);
}

/* a transfer failed; ok: when one last worked. 1: the stick hangs */
static int hangs(struct trouble* t, unsigned ok)
{
    const unsigned now = now_ms();
    if (!t->n || now - t->last > HUNG_GAP || (int)(ok - t->first) >= 0) {
        t->first = now;
        t->n = 0;
    }
    t->last = now;
    ++t->n;
    return g_stopping ? t->n >= HUNG_STOP_FAILS && now - t->first >= HUNG_STOP_MS
                      : t->n >= HUNG_FAILS && now - t->first >= HUNG_MS;
}

static void ctrl_result(struct wusb* u, int ok)   /* with cm */
{
    if (ok)
        u->ctrl_ok = now_ms();
    else if (!u->gone && !u->hung && hangs(&u->t, u->ctrl_ok)) {
        say("usb: the stick has not answered %u requests in %u ms: it hangs", u->t.n, u->t.last - u->t.first);
        u->hung = 1;
    }
}

static const struct wusb_id* known(unsigned v, unsigned p)
{
    const struct wusb_id* i;
    for (i = WUSB_IDS; i->vendor; ++i)
        if (i->vendor == v && i->product == p)
            return i;
    return 0;
}

static void inserted(struct usbd_connection* c, usbd_device_instance_t* d)
{
    unsigned i;
    (void)c;
    if (!known(d->ident.vendor, d->ident.device))
        return;
    say("usb: %04x:%04x device %u configuration %u interface %u", (unsigned)d->ident.vendor,
        (unsigned)d->ident.device, (unsigned)d->devno, (unsigned)d->config, (unsigned)d->iface);
    pthread_mutex_lock(&g_m);
    for (i = 0; i < 16 && g_have[i]; ++i) {
    }
    if (i < 16) {
        g_inst[i] = *d;
        g_have[i] = 1;
    }
    pthread_mutex_unlock(&g_m);
}

static void removed(struct usbd_connection* c, usbd_device_instance_t* d)
{
    unsigned i;
    struct wusb* u;
    (void)c;
    pthread_mutex_lock(&g_m);
    for (i = 0; i < 16; ++i)
        if (g_have[i] && g_inst[i].path == d->path && g_inst[i].devno == d->devno)
            g_have[i] = 0;
    u = g_open;
    if (u && u->inst.path == d->path && u->inst.devno == d->devno && !u->gone) {
        u->gone = 1;
        say("usb: the Wi-Fi stick was unplugged");
    }
    pthread_mutex_unlock(&g_m);
}

/* the USB stack's other notices for the stick (types not documented): to see whether BMW's media launcher's USB reset
 * of it (nbt_wifi.c, LAUNCHER_MS) reaches us */
static void event(struct usbd_connection* c, usbd_device_instance_t* d, _Uint16t type)
{
    (void)c;
    if (known(d->ident.vendor, d->ident.device))
        say("usb: event %u for device %u", (unsigned)type, (unsigned)d->devno);
}

int wusb_start(void)
{
    usbd_connect_parm_t parm;
    static usbd_funcs_t funcs;
    static usbd_device_ident_t ident;
    int rc;
    memset(&parm, 0, sizeof(parm));
    memset(&funcs, 0, sizeof(funcs));
    ident.vendor = ident.device = ident.dclass = ident.subclass = ident.protocol = USBD_CONNECT_WILDCARD;
    funcs.nentries = _USBDI_NFUNCS;
    funcs.insertion = inserted;
    funcs.removal = removed;
    funcs.event = event;
    parm.vusb = USB_VERSION;
    parm.vusbd = USBD_VERSION;
    parm.ident = &ident;
    parm.funcs = &funcs;
    parm.connect_wait = 1;
    rc = usbd_connect(&parm, &g_conn);
    if (rc != EOK) {
        say("usb: connection to the USB stack failed: %s", strerror(rc));
        g_conn = 0;
        return -1;
    }
    return 0;
}

void wusb_stop(void)
{
    if (g_conn)
        usbd_disconnect(g_conn);
    g_conn = 0;
}

const struct wusb_id* wusb_present(void)
{
    const struct wusb_id* id = 0;
    unsigned i;
    pthread_mutex_lock(&g_m);
    for (i = 0; i < 16 && !id; ++i)
        if (g_have[i])
            id = known(g_inst[i].ident.vendor, g_inst[i].ident.device);
    pthread_mutex_unlock(&g_m);
    return id;
}

static void cond_mono(pthread_cond_t* c)
{
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(c, &a);
    pthread_condattr_destroy(&a);
}

static int pipe_setup(struct wusb* u, usbd_descriptors_t* ep, struct pipe* p, unsigned size)
{
    int rc = usbd_open_pipe(u->dev, ep, &p->pipe);
    if (rc != EOK) {
        say("usb: pipe %02x: %s", ep->endpoint.bEndpointAddress, strerror(rc));
        return -1;
    }
    p->in = (ep->endpoint.bEndpointAddress & 0x80) != 0;
    p->size = size;
    p->urb = usbd_alloc_urb(0);
    p->buf = (unsigned char*)usbd_alloc(size);
    p->next = p->in ? (unsigned char*)usbd_alloc(size) : 0;
    pthread_mutex_init(&p->xm, 0);
    pthread_mutex_init(&p->m, 0);
    cond_mono(&p->c);
    return p->urb && p->buf && (p->next || !p->in) ? 0 : -1;
}

/* is this interface the stick's Wi-Fi? Interface 0 always was; only Bluetooth (class e0) there says no. Of the others the
 * vendor-specific one, as Linux matches it (ff/ff/ff) */
static int wifi_face(unsigned iface, unsigned cls)
{
    return iface ? cls == 0xff : cls != 0xe0;
}

struct wusb* wusb_open(void)
{
    struct wusb* u;
    struct usbd_desc_node *node, *ifc_node, *ep_node;
    usbd_descriptors_t *d, *e;
    unsigned i, tries;
    int rc = -1, k;
    if (!g_conn)
        return 0;
    u = (struct wusb*)calloc(1, sizeof(*u));
    if (!u)
        return 0;
    pthread_mutex_init(&u->cm, 0);
    for (tries = 0; tries < 20 && !u->dev; ++tries) {
        for (i = 0; i < 16 && !u->dev; ++i) {
            usbd_device_instance_t inst;
            int have;
            pthread_mutex_lock(&g_m);
            have = g_have[i];
            inst = g_inst[i];
            pthread_mutex_unlock(&g_m);
            if (!have || inst.alternate)
                continue;
            rc = usbd_attach(g_conn, &inst, 0, &u->dev);
            if (rc == EOK) {
                usbd_interface_descriptor_t* f = usbd_interface_descriptor(u->dev, (unsigned char)inst.config,
                                                                           (unsigned char)inst.iface, 0, &ifc_node);
                if (f ? wifi_face(inst.iface, f->bInterfaceClass) : !inst.iface)
                    u->inst = inst;
                else {
                    if (!tries)
                        say("usb: interface %u is not the Wi-Fi (class %02x)", (unsigned)inst.iface, f ? f->bInterfaceClass : 0);
                    usbd_detach(u->dev);
                    u->dev = 0;
                }
            } else {
                u->dev = 0;
                if (tries == 0 || tries == 19)
                    say("usb: attach to the stick's interface %u: %s%s", (unsigned)inst.iface, strerror(rc),
                        rc == EBUSY ? " (another driver holds it)" : "");
            }
        }
        if (!u->dev)
            usleep(250000);
    }
    if (!u->dev) {
        free(u);
        return 0;
    }
    d = usbd_parse_descriptors(u->dev, 0, USB_DESC_DEVICE, 0, &node);
    if (!d || usbd_open_pipe(u->dev, d, &u->ctrl) != EOK || !(u->curb = usbd_alloc_urb(0)) ||
        !(u->cbuf = (unsigned char*)usbd_alloc(4096))) {
        say("usb: the stick's default pipe could not be opened");
        wusb_close(u);
        return 0;
    }
    if (!usbd_interface_descriptor(u->dev, (unsigned char)u->inst.config, (unsigned char)u->inst.iface, 0, &ifc_node)) {
        say("usb: the stick has no interface %u", (unsigned)u->inst.iface);
        wusb_close(u);
        return 0;
    }
    /* the endpoints in descriptor order, as rtwn_usb_setup_endpoints() takes them */
    for (k = 0; (e = usbd_parse_descriptors(u->dev, ifc_node, USB_DESC_ENDPOINT, k, &ep_node)) != 0; ++k) {
        if ((e->endpoint.bmAttributes & 3) != 2)
            continue;   /* not bulk */
        if (e->endpoint.bEndpointAddress & 0x80) {
            /* rtw88's RTW_USB_MAX_RECVBUF_SZ, rtw89's RTW89_USB_RECVBUF_SZ (20480); rtwn reads 24 * 512 */
            if (u->nin < 4 && pipe_setup(u, e, u->nin ? &u->more_in[u->nin - 1] : &u->in, 32768)) {
                wusb_close(u);
                return 0;
            }
            if (u->nin < 4)
                u->ep_in[u->nin++] = e->endpoint.bEndpointAddress;
        } else if (u->nout < 8) {
            u->ep_out[u->nout] = e->endpoint.bEndpointAddress;
            if (pipe_setup(u, e, &u->out[u->nout], 32768)) {   /* RTWN_USB_TXBUFSZ 16384; mt76's firmware chunks */
                wusb_close(u);
                return 0;
            }
            ++u->nout;
        }
    }
    if (!u->in.pipe || !u->nout) {
        say("usb: the stick has no bulk pipes (in %d, out %u)", u->in.pipe != 0, u->nout);
        wusb_close(u);
        return 0;
    }
    say("usb: stick device %u interface %u: %u bulk in, %u bulk out", (unsigned)u->inst.devno, (unsigned)u->inst.iface, u->nin, u->nout);
    u->ctrl_ok = u->out_ok = now_ms();
    g_open = u;
    return u;
}

int wusb_gone(const struct wusb* u)
{
    return u->gone;
}

int wusb_wedged(const struct wusb* u)
{
    return u->wedged || u->hung;
}

void wusb_give_up(struct wusb* u)
{
    if (!u->hung && !u->gone)
        say("usb: the stick's driver has given it up");
    u->hung = 1;
}

void wusb_stopping(void)
{
    g_stopping = 1;
}

unsigned wusb_nout(const struct wusb* u)
{
    return u->nout;
}

unsigned wusb_nin(const struct wusb* u)
{
    return u->nin;
}

unsigned wusb_ep(const struct wusb* u, int in, unsigned i)
{
    return in ? (i < u->nin ? u->ep_in[i] : 0) : (i < u->nout ? u->ep_out[i] : 0);
}

int wusb_ctrl(struct wusb* u, unsigned type, unsigned request, unsigned value, unsigned index, void* buf, unsigned n,
              unsigned ms)
{
    const int in = (type & 0x80) != 0;
    _Uint32t status = 0, actual = 0;
    int rc;
    if (u->gone || u->hung)
        return -ENXIO;
    if (n > 4096)
        return -EINVAL;
    pthread_mutex_lock(&u->cm);
    if (!in && n)
        memcpy(u->cbuf, buf, n);
    usbd_setup_vendor(u->curb, in ? URB_DIR_IN : URB_DIR_OUT, (_Uint16t)request, (_Uint16t)type, (_Uint16t)value,
                      (_Uint16t)index, u->cbuf, n);
    rc = usbd_io(u->curb, u->ctrl, 0, 0, ms ? ms : 500);
    usbd_urb_status(u->curb, &status, &actual);
    if (rc == EOK && in && actual)
        memcpy(buf, u->cbuf, actual > n ? n : actual);
    if (rc == ENODEV || rc == ENXIO)
        u->gone = 1;
    ctrl_result(u, rc == EOK);
    pthread_mutex_unlock(&u->cm);
    if (u->gone || u->hung)
        return -ENXIO;
    return rc == EOK ? (int)actual : -(rc ? rc : EIO);
}

int wusb_reg(struct wusb* u, int in, unsigned addr, void* buf, unsigned n)
{
    int tries, rc = EIO;
    if (u->gone || u->hung)
        return ENXIO;
    if (n > 256)
        return EINVAL;
    pthread_mutex_lock(&u->cm);
    for (tries = 0; tries < 10 && !u->gone && !u->hung; ++tries) {
        _Uint32t status = 0, actual = 0;
        if (!in)
            memcpy(u->cbuf, buf, n);
        usbd_setup_vendor(u->curb, in ? URB_DIR_IN : URB_DIR_OUT, 0x05, in ? 0xc0 : 0x40, (unsigned short)addr, 0,
                          u->cbuf, n);
        rc = usbd_io(u->curb, u->ctrl, 0, 0, 250);
        usbd_urb_status(u->curb, &status, &actual);
        ctrl_result(u, rc == EOK);
        if (rc == EOK && actual == n) {
            if (in)
                memcpy(buf, u->cbuf, n);
            break;
        }
        if (rc == ENODEV || rc == ENXIO) {
            u->gone = 1;
            break;
        }
        if (rc == EOK)
            rc = EIO;   /* short */
        usleep(10000);
    }
    pthread_mutex_unlock(&u->cm);
    if (rc != EOK && !u->gone && !u->hung)
        say("usb: register %04x %s failed: %s", addr, in ? "read" : "write", strerror(rc));
    return u->gone || u->hung ? ENXIO : rc;
}

static void done(struct usbd_urb* urb, struct usbd_pipe* pipe, void* arg)
{
    struct pipe* p = (struct pipe*)arg;
    static volatile int first = 1;
    _Uint32t status = 0, actual = 0;
    (void)pipe;
    if (first) {   /* the USB library's thread, as the stack itself (21): before the head unit's pages and the decoding */
        struct sched_param sp;
        int policy;
        first = 0;
        if (!pthread_getschedparam(pthread_self(), &policy, &sp)) {
            sp.sched_priority = 21;
            pthread_setschedparam(pthread_self(), SCHED_RR, &sp);
        }
    }
    usbd_urb_status(urb, &status, &actual);
    pthread_mutex_lock(&p->m);
    p->status = (unsigned)status;
    p->actual = (unsigned)actual;
    p->done = 1;
    pthread_cond_broadcast(&p->c);
    pthread_mutex_unlock(&p->m);
}

static int wait_done(struct pipe* p, unsigned ms)
{
    struct timespec t;
    int r = 0, d;
    clock_gettime(CLOCK_MONOTONIC, &t);
    t.tv_sec += ms / 1000;
    t.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (t.tv_nsec >= 1000000000L) {
        ++t.tv_sec;
        t.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&p->m);
    while (!p->done && (r == 0 || r == EINTR))
        r = pthread_cond_timedwait(&p->c, &p->m, &t);
    d = p->done;
    pthread_mutex_unlock(&p->m);
    return d;
}

static volatile int g_closing;

/* one transfer on a pipe out (see the top of the file); *actual: bytes moved */
static int xfer(struct wusb* u, struct pipe* p, const void* data, unsigned n, unsigned ms, unsigned* actual)
{
    int rc;
    *actual = 0;
    if (n > p->size || g_closing || u->gone || u->hung)
        return u->gone || u->hung ? ENXIO : EINVAL;
    if (u->wedged)
        return EIO;
    memcpy(p->buf, data, n);
    p->done = 0;
    usbd_setup_bulk(p->urb, URB_DIR_OUT, p->buf, n);
    rc = usbd_io(p->urb, p->pipe, done, p, USBD_TIME_INFINITY);
    if (rc != EOK)
        return rc;
    p->pending = 1;
    if (!wait_done(p, ms)) {
        usbd_abort_pipe(p->pipe);
        if (!wait_done(p, 2000)) {
            say("usb: a transfer did not end after its abort (pipe wedged: resetting)");
            u->wedged = 1;
            return EIO;
        }
        p->pending = 0;
        return ETIMEDOUT;
    }
    p->pending = 0;
    *actual = p->actual;
    if (p->status & (USBD_STATUS_CMP_ERR | USBD_STATUS_ABORTED))
        return EIO;
    return EOK;
}

int wusb_out(struct wusb* u, unsigned i, const void* buf, unsigned n, unsigned ms)
{
    unsigned actual = 0;
    int rc;
    if (i >= u->nout)
        return EINVAL;
    pthread_mutex_lock(&u->out[i].xm);
    rc = xfer(u, &u->out[i], buf, n, ms, &actual);
    if (!rc)
        u->out_ok = now_ms();
    else if (rc != EINVAL && !u->gone && !u->hung && !u->wedged && hangs(&u->out[i].t, u->out_ok)) {
        /* its registers may still answer: they switch the radio off (the driver's stop) */
        say("usb: the stick has not taken %u transfers in %u ms: it hangs", u->out[i].t.n,
            u->out[i].t.last - u->out[i].t.first);
        u->wedged = 1;
    }
    pthread_mutex_unlock(&u->out[i].xm);
    return rc ? rc : actual == n ? 0 : EIO;
}

int wusb_in(struct wusb* u, void* buf, unsigned n, unsigned ms)
{
    return wusb_in_pipe(u, 0, buf, n, ms);
}

/* a read into p->buf goes to the stack; it stays there until something comes */
static int read_start(struct pipe* p, unsigned n)
{
    int rc;
    p->done = 0;
    usbd_setup_bulk(p->urb, URB_DIR_IN | URB_SHORT_XFER_OK, p->buf, n);
    rc = usbd_io(p->urb, p->pipe, done, p, USBD_TIME_INFINITY);
    p->pending = rc == EOK;
    return rc;
}

/* with p->xm */
static int read_pipe(struct wusb* u, struct pipe* p, void* buf, unsigned n, unsigned ms)
{
    unsigned char* got;
    unsigned actual;
    if (n > p->size || g_closing || (!p->pending && (u->gone || read_start(p, n) != EOK))) {
        if (!u->gone)
            usleep(50000);   /* an error: not at once again */
        return u->gone ? -1 : 0;
    }
    if (!wait_done(p, ms))
        return 0;   /* still with the stack: the next call waits for it */
    p->pending = 0;
    actual = p->actual < n ? p->actual : n;
    if (p->status & (USBD_STATUS_CMP_ERR | USBD_STATUS_ABORTED)) {
        if (!u->gone)
            usleep(50000);
        return u->gone ? -1 : 0;
    }
    got = p->buf;
    p->buf = p->next;
    p->next = got;
    if (!u->gone && !g_closing)
        read_start(p, n);   /* refused: the next call tries it again */
    memcpy(buf, got, actual);
    return (int)actual;
}

int wusb_in_pipe(struct wusb* u, unsigned i, void* buf, unsigned n, unsigned ms)
{
    struct pipe* p = i ? &u->more_in[i - 1] : &u->in;
    int rc;
    if (i >= u->nin)
        return -1;
    pthread_mutex_lock(&p->xm);
    rc = read_pipe(u, p, buf, n, ms);
    pthread_mutex_unlock(&p->xm);
    return rc;
}

int wusb_close(struct wusb* u)
{
    struct pipe* all[12];
    unsigned i, n = 0, round, left = 0;
    if (!u)
        return 0;
    pthread_mutex_lock(&g_m);
    if (g_open == u)
        g_open = 0;
    pthread_mutex_unlock(&g_m);
    all[n++] = &u->in;
    for (i = 1; i < u->nin; ++i)
        all[n++] = &u->more_in[i - 1];
    for (i = 0; i < u->nout; ++i)
        all[n++] = &u->out[i];
    g_closing = 1;
    for (round = 0; round < 2; ++round) {
        left = 0;
        for (i = 0; i < n; ++i) {
            struct pipe* p = all[i];
            if (!p->pipe || !p->pending)
                continue;
            if (!p->done) {
                usbd_abort_pipe(p->pipe);
                if (!wait_done(p, 2000)) {
                    ++left;
                    continue;
                }
            }
            p->pending = 0;
        }
        usleep(50000);
    }
    if (left)
        say("usb: %u transfer(s) did not end before closing", left);
    for (i = 0; i < n; ++i) {
        struct pipe* p = all[i];
        if (p->pipe && !p->pending)
            usbd_close_pipe(p->pipe);
        if (p->urb && !p->pending)
            usbd_free_urb(p->urb);
        if (p->buf && !p->pending)
            usbd_free(p->buf);
        if (p->next && !p->pending)
            usbd_free(p->next);
    }
    if (u->ctrl)
        usbd_close_pipe(u->ctrl);
    if (u->curb)
        usbd_free_urb(u->curb);
    if (u->cbuf)
        usbd_free(u->cbuf);
    if (u->dev && !left)
        usbd_detach(u->dev);
    g_closing = 0;
    if (!left)
        free(u);   /* with a transfer left in the stack its memory stays (the callback may still come) */
    return (int)left;
}

int wusb_eject(void)
{
    static const unsigned char scsi[2][6] = {{0x1e, 0, 0, 0, 0, 0}, {0x1b, 0, 0, 0, 2, 0}};   /* allow removal; stop and eject */
    struct wusb* u = wusb_open();
    unsigned char b[31], csw[64];
    int k, rc = 0;
    if (!u)
        return -1;
    for (k = 0; k < 2 && !u->gone && !rc; ++k) {
        memset(b, 0, sizeof(b));
        memcpy(b, "USBC", 4);     /* the command block of USB mass storage: signature, tag, no data, LUN 0, 6 bytes */
        b[4] = (unsigned char)(k + 1);
        b[14] = 6;
        memcpy(b + 15, scsi[k], 6);
        rc = wusb_out(u, 0, b, sizeof(b), 2000);
        if (!rc && !u->gone)
            wusb_in(u, csw, sizeof(csw), 2000);   /* its answer; after the eject maybe none */
    }
    if (u->gone)
        rc = 0;   /* gone in the middle of it: that is what was asked for */
    wusb_close(u);
    return rc ? -1 : 0;
}

void wusb_spin_us(unsigned us)
{
    if (us >= 1000)
        usleep(us);
    else if (us)
        nanospin_ns(us * 1000ul);
}
