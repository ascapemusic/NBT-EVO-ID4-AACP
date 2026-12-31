/* PC test: a Wi-Fi stick that hangs is noticed, one that works is never taken for it (wifi_usb.c), with the USB code of rtw88,
 * rtw89 and mt76 over it. The time is this test's own (-Dclock_gettime=t_clock -Dusleep=t_usleep).
 * SPDX-License-Identifier: GPL-3.0-only      Built by tests/test_carplay_host.sh wifi. */
#include <errno.h>
#include <stdarg.h>
#include "hang.h"
static int nanospin_ns(unsigned long n) { (void)n; return 0; }
#include <pthread.h>
static int t_wait(pthread_cond_t* c, pthread_mutex_t* m, const struct timespec* t) { (void)c; (void)m; (void)t; return ETIMEDOUT; }
#define pthread_cond_timedwait t_wait   /* what is to come here has come already */
#include "wifi_usb.c"
struct wusb_id WUSB_IDS[] = {{0, 0, 0, 0}};
void say(const char* f, ...) { va_list a; va_start(a, f); printf("     "); vprintf(f, a); printf("\n"); va_end(a); }
struct usbd_urb { unsigned len, status, actual; unsigned char* b; };
struct wusb* g_stick;
int g_ctrl_rc, g_out_rc;
unsigned g_ctrl_n, g_out_n;
static long long g_ms = 1000000, g_well;   /* g_well: its registers answer again from then on */
static int bad;
void ok(const char* w, int v) { printf("%s %s\n", v ? "ok  " : "FAIL", w); bad += !v; }
int t_clock(clockid_t c, struct timespec* t) { (void)c; t->tv_sec = g_ms / 1000; t->tv_nsec = g_ms % 1000 * 1000000; return 0; }
int t_usleep(useconds_t us) { g_ms += (us + 999) / 1000; return 0; }
void pass_ms(unsigned ms) { g_ms += ms; }
unsigned now(void) { return (unsigned)g_ms; }
int usbd_setup_bulk(struct usbd_urb* u, _Uint32t fl, void* a, _Uint32t n) { (void)fl; u->b = a; u->len = n; return EOK; }
int usbd_setup_vendor(struct usbd_urb* u, _Uint32t f, _Uint16t r, _Uint16t t, _Uint16t v, _Uint16t i, void* a, _Uint32t n) { (void)r; (void)t; (void)v; (void)i; return usbd_setup_bulk(u, f, a, n); }
static struct { struct usbd_urb* u; struct usbd_pipe* p; usbd_cbf_t f; void* h; } g_held;
int usbd_io(struct usbd_urb* u, struct usbd_pipe* p, usbd_cbf_t f, void* h, _Uint32t t)
{
    if (!f) {   /* the control pipe */
        if (g_well && g_ms >= g_well)
            g_ctrl_rc = g_well = 0;
        ++g_ctrl_n;
        u->actual = g_ctrl_rc ? 0 : u->len;
        g_ms += g_ctrl_rc == ETIMEDOUT ? t : 1;
        return g_ctrl_rc;
    }
    ++g_out_n;
    if (g_out_rc == ETIMEDOUT) {   /* until it is aborted */
        g_ms += 1000;
        g_held.u = u; g_held.p = p; g_held.f = f; g_held.h = h;
        return EOK;
    }
    g_ms += 1;
    u->actual = g_out_rc ? 0 : u->len;
    u->status = g_out_rc ? USBD_STATUS_CMP_ERR : USBD_STATUS_CMP;
    f(u, p, h);
    return EOK;
}
int usbd_urb_status(struct usbd_urb* u, _Uint32t* s, _Uint32t* a) { *s = u->status; *a = u->actual; return EOK; }
int usbd_abort_pipe(struct usbd_pipe* p) { struct usbd_urb* u = g_held.u; (void)p; if (u) { g_held.u = 0; u->actual = 0; u->status = USBD_STATUS_CMP_ERR | USBD_STATUS_ABORTED; g_held.f(u, g_held.p, g_held.h); } return EOK; }
struct usbd_urb* usbd_alloc_urb(struct usbd_urb* l) { (void)l; return calloc(1, sizeof(struct usbd_urb)); }
struct usbd_urb* usbd_free_urb(struct usbd_urb* u) { free(u); return 0; }
void* usbd_alloc(size_t n) { return calloc(1, n); }
void usbd_free(void* p) { free(p); }
int usbd_open_pipe(struct usbd_device* d, usbd_descriptors_t* e, struct usbd_pipe** p) { (void)d; (void)e; *p = (struct usbd_pipe*)&bad; return EOK; }
int usbd_close_pipe(struct usbd_pipe* p) { (void)p; return EOK; }
/* not reached by this test */
int usbd_connect(usbd_connect_parm_t* p, struct usbd_connection** c) { (void)p; (void)c; return ENODEV; }
int usbd_disconnect(struct usbd_connection* c) { (void)c; return EOK; }
int usbd_attach(struct usbd_connection* c, usbd_device_instance_t* i, size_t e, struct usbd_device** d) { (void)c; (void)i; (void)e; (void)d; return ENODEV; }
int usbd_detach(struct usbd_device* d) { (void)d; return EOK; }
usbd_interface_descriptor_t* usbd_interface_descriptor(struct usbd_device* d, _Uint8t c, _Uint8t i, _Uint8t a, struct usbd_desc_node** n) { (void)d; (void)c; (void)i; (void)a; (void)n; return 0; }
usbd_descriptors_t* usbd_parse_descriptors(struct usbd_device* d, struct usbd_desc_node* i, _Uint8t t, int x, struct usbd_desc_node** o) { (void)d; (void)i; (void)t; (void)x; (void)o; return 0; }

void fresh(void)   /* as wusb_open() leaves it */
{
    usbd_descriptors_t ep;
    struct wusb* u = calloc(1, sizeof(*u));   /* the one before stays: nothing of this test runs long */
    unsigned i;
    memset(&ep, 0, sizeof(ep));
    pthread_mutex_init(&u->cm, 0);
    u->curb = usbd_alloc_urb(0);
    u->cbuf = usbd_alloc(4096);
    for (i = 0; i < 3; ++i) {
        ep.endpoint.bEndpointAddress = (_Uint8t)(5 + i);
        pipe_setup(u, &ep, &u->out[i], 4096);
        u->ep_out[i] = (unsigned char)(5 + i);
    }
    u->nout = 3;
    g_ctrl_rc = g_out_rc = 0;
    g_ctrl_n = g_out_n = 0;
    g_ms += 1000;
    g_stick = u;
}

static void usb_layer(void)
{
    unsigned char b[64] = {0};
    unsigned t0, i;
    fresh();
    for (i = 0; i < 600; ++i) {   /* ten minutes in which 9 of 10 fail, now and then all for 8 s */
        g_ctrl_rc = i % 10 ? ETIMEDOUT : 0;
        g_out_rc = i % 10 ? EIO : 0;
        wusb_ctrl(g_stick, 0xc0, 5, 0, 0, b, 4, 500);
        wusb_out(g_stick, i % 3, b, 60, 1000);
        g_ms += 300;
    }
    ok("often failing, but something works within 10 s each time: never taken for hanging", !wusb_wedged(g_stick));
    fresh();
    g_out_rc = ETIMEDOUT;
    for (i = 0; i < 9; ++i)
        wusb_out(g_stick, 0, b, 60, 1000);
    ok("9 s without a transfer out: not yet", !wusb_wedged(g_stick));
    g_out_rc = 0; wusb_out(g_stick, 2, b, 60, 1000); g_out_rc = ETIMEDOUT;
    for (i = 0; i < 9; ++i)
        wusb_out(g_stick, 0, b, 60, 1000);
    ok("one on another pipe went through: counted anew", !wusb_wedged(g_stick));
    for (i = 0; i < 4; ++i)
        wusb_out(g_stick, 0, b, 60, 1000);
    ok("more than 10 s: it hangs", wusb_wedged(g_stick));
    i = g_out_n;
    ok("... nothing is sent any more, its registers are still used", wusb_out(g_stick, 1, b, 60, 1000) && g_out_n == i && !wusb_reg(g_stick, 0, 0x100, b, 4));
    fresh();
    g_ctrl_rc = EIO;
    for (i = 0; i < 40; ++i) {   /* one failure a minute, nothing else asked */
        wusb_ctrl(g_stick, 0xc0, 5, 0, 0, b, 4, 500);
        g_ms += 60000;
    }
    ok("single failures a minute apart: not hanging", !wusb_wedged(g_stick));
    fresh();
    g_ctrl_rc = ETIMEDOUT;
    t0 = now();
    for (i = 0; i < 1000 && !wusb_wedged(g_stick); ++i)
        wusb_reg(g_stick, 1, 0x100, b, 4);
    ok("no register answers: noticed after 10 to 13 s", wusb_wedged(g_stick) && now() - t0 >= 10000 && now() - t0 < 13000);
    i = g_ctrl_n;
    ok("... and nothing is asked any more", wusb_reg(g_stick, 1, 0x100, b, 4) == ENXIO && wusb_ctrl(g_stick, 0xc0, 5, 0, 0, b, 4, 500) == -ENXIO && wusb_out(g_stick, 0, b, 60, 1000) == ENXIO && g_ctrl_n == i);
}

static void family(const struct family* f)
{
    char w[200];
    unsigned i, n, m, t0;
#define SAY(...) (snprintf(w, sizeof(w), __VA_ARGS__), w)
    fresh(); f->start();
    ok(SAY("%s: a stick that works", f->name), f->reg() && (n = g_out_n, f->frame(), g_out_n > n));
    g_out_rc = ETIMEDOUT; f->frame(); f->frame(); f->frame(); g_out_rc = 0;
    n = g_out_n; m = g_ctrl_n;
    f->frame();
    ok(SAY("%s: three transfers took too long: the next ones still go out", f->name), g_out_n > n && f->reg() && g_ctrl_n > m && !wusb_wedged(g_stick));
    g_out_rc = EIO; f->frame(); g_out_rc = 0; n = g_out_n; f->frame();
    ok(SAY("%s: one ended with an error: the same", f->name), g_out_n > n && f->reg() && !wusb_wedged(g_stick));
    for (i = 0; i < 2; ++i) {
        fresh(); f->start(); f->reg();
        g_ctrl_rc = i ? EIO : ETIMEDOUT;
        g_well = g_ms + 8000;
        for (n = 0; n < 5000 && g_well; ++n) {
            f->reg();
            g_ms += 1;
        }
        ok(SAY("%s: no answer for 8 s (%s), then it works again: goes on", f->name, i ? "errors" : "silent"), !g_well && !wusb_wedged(g_stick) && f->reg());
        g_well = 0;
        g_ctrl_rc = i ? EIO : ETIMEDOUT;
        for (n = 0, t0 = now(); n < 2000 && !wusb_wedged(g_stick); ++n) {
            f->reg();
            g_ms += 10;
        }
        ok(SAY("%s: it answers no more (%s): noticed after %u ms", f->name, i ? "errors" : "silent", now() - t0), wusb_wedged(g_stick) && now() - t0 >= 9000 && now() - t0 < 16000);
    }
    fresh(); f->start(); f->reg();
    g_out_rc = ETIMEDOUT;
    for (n = 0, t0 = now(); n < 100 && !wusb_wedged(g_stick); ++n)
        f->frame();
    ok(SAY("%s: it takes no frame any more: noticed after %u ms", f->name, now() - t0), wusb_wedged(g_stick) && now() - t0 >= 10000 && now() - t0 < 16000);
}

int main(void)
{
    static const struct family* const F[] = {&fam_rtw88, &fam_rtw89, &fam_mt76};
    unsigned char b[64] = {0};
    unsigned t0, i;
    setvbuf(stdout, 0, _IONBF, 0);
    usb_layer();
    for (i = 0; i < 3; ++i)
        family(F[i]);
    /* Stop, last: it stays */
    wusb_stopping();
    fresh();
    g_ctrl_rc = ETIMEDOUT;
    wusb_ctrl(g_stick, 0xc0, 5, 0, 0, b, 4, 500); g_ctrl_rc = 0;
    ok("Stop: one failure does not keep the radio from being switched off", !wusb_reg(g_stick, 0, 0x100, b, 4));
    for (i = 0; i < 3; ++i) {
        unsigned k;
        fresh(); F[i]->start(); F[i]->reg();
        g_ctrl_rc = g_out_rc = ETIMEDOUT;
        for (k = 0, t0 = now(); k < 50; ++k) {   /* what is left to do on a stick that answers nothing */
            F[i]->reg();
            F[i]->frame();
        }
        printf("     %u ms\n", now() - t0);
        ok("Stop: a silent stick is left alone within 6 s (aa.sh kills after 10)", now() - t0 <= 6000);
    }
    printf(bad ? "FAILED\n" : "STICK HANG TEST OK\n");
    return bad != 0;
}
