/* Host test of cp_usb.c's usb_send(): 512-byte packets, every byte once; a packet that is not taken ends the message with a
 * short packet and says "refused"; gives up in time.
 * SPDX-License-Identifier: GPL-3.0-only
 * The functions are cut out of cp_usb.c as they are (see build line), the USB stack is the few lines below: it says
 * nothing about the car's stack.
 *   scripts/test_host.py cuts part.inc out (from "static void done(" to the end of usb_send), then
 *   gcc -std=gnu99 -Wall -Wextra -I. -I<dir of part.inc> test_usb_send_host.c -lpthread -o t && ./t
 */
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define EOK 0
#define _Uint32t uint32_t
enum { URB_DIR_IN = 1, URB_DIR_OUT = 2, URB_SHORT_XFER_OK = 4 };
#define USBD_TIME_INFINITY 0xffffffffu
struct usbd_urb { uint32_t status, actual, n; unsigned char* b; };
struct usbd_pipe { int dummy; };
struct usb_pipe {
    struct usbd_urb* urb; struct usbd_pipe* pipe; unsigned char* buf; unsigned size, status, actual;
    int in, interrupt, pending, done; pthread_mutex_t m; pthread_cond_t c; unsigned packet, max_in;
};
static volatile int g_closing, g_gone;
static struct usb_pipe* g_mux_out;
static long long ms_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }
static char g_said[300];
static void say(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_said, sizeof(g_said), f, a); va_end(a); }

/* the stack: plan[i] = how many bytes submission i takes; -1 = all at once; after the plan the last entry stays */
static int plan[8], plans, ios, aborts, late_abort;
static unsigned char got[8192];
static unsigned ngot, hang;
enum { LATE = 1 << 20 };   /* all taken, but no word of it until the abort */
typedef void (*cb_t)(struct usbd_urb*, struct usbd_pipe*, void*);
static cb_t g_cb; static void* g_arg; static struct usbd_urb* g_u;
static void usbd_setup_bulk(struct usbd_urb* u, uint32_t f, void* b, uint32_t n) { (void)f; u->b = b; u->n = n; }
static void usbd_setup_interrupt(struct usbd_urb* u, uint32_t f, void* b, uint32_t n) { usbd_setup_bulk(u, f, b, n); }
static int usbd_urb_status(struct usbd_urb* u, _Uint32t* s, _Uint32t* a) { *s = u->status; *a = u->actual; return 0; }
static void take(struct usbd_urb* u, unsigned n) { memcpy(got + ngot, u->b, n); ngot += n; }
static int usbd_io(struct usbd_urb* u, struct usbd_pipe* p, cb_t cb, void* arg, uint32_t t)
{
    const int x = plan[ios < plans ? ios : plans - 1];
    (void)t;
    ++ios;
    g_cb = cb; g_arg = arg; g_u = u;
    if (x == -2) return ENODEV;
    if (x > 0 && x & LATE) { take(u, x & ~LATE); hang = x & ~LATE; return 0; }
    if (x < 0 || (unsigned)x >= u->n) { take(u, u->n); u->status = 1; u->actual = u->n; cb(u, p, arg); return 0; }
    take(u, x); hang = x;
    return 0;
}
static int usbd_abort_pipe(struct usbd_pipe* p) { ++aborts; if (late_abort) return 0; g_u->status = 0x0a000000; g_u->actual = hang; g_cb(g_u, p, g_arg); return 0; }
void deadline_mono(struct timespec* t, unsigned ms)
{
    clock_gettime(CLOCK_MONOTONIC, t);
    t->tv_nsec += (long)(ms % 1000) * 1000000L;
    t->tv_sec += ms / 1000 + t->tv_nsec / 1000000000L;
    t->tv_nsec %= 1000000000L;
}
#include "part.inc"

static int bad;
static struct usbd_urb urb; static struct usbd_pipe pipe_; static unsigned char buf[8192], data[8192];
static void run(const char* name, unsigned n, int rcw, unsigned gotw, int iosw, long long maxms, int np, ...)
{
    struct usb_pipe p = { &urb, &pipe_, buf, sizeof(buf), 0, 0, 0, 0, 0, 0, PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER };
    const unsigned long long sent0 = g_out_sent, refused0 = g_out_refused;
    va_list a; long long t0; int rc, ok; unsigned whole;
    va_start(a, np); for (plans = 0; plans < np; ++plans) plan[plans] = va_arg(a, int); va_end(a);
    ios = aborts = 0; ngot = 0; g_said[0] = 0;
    t0 = ms_now();
    rc = usb_send(&p, data, n);
    t0 = ms_now() - t0;
    whole = ngot < n ? ngot / 512 * 512 : n;   /* behind it only the short packet that ends a refused message */
    ok = rc == rcw && ngot == gotw && (iosw < 0 || ios == iosw) && t0 <= maxms && !memcmp(got, data, whole) &&
         g_out_sent - sent0 == (rc == 0) && g_out_refused - refused0 == (rc == 1);
    printf("%s %s: %d, %u bytes of %u taken, %d submissions, %lld ms\n", ok ? "OK  " : "FAIL", name, rc, ngot, n, ios, t0);
    bad += !ok;
}
int main(void)
{
    unsigned i, actual;
    struct usb_pipe p = { &urb, &pipe_, buf, sizeof(buf), 0, 0, 0, 0, 0, 0, PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER };
    for (i = 0; i < sizeof(data); ++i) data[i] = (unsigned char)(i * 7 + i / 251);
    run("one packet", 36, 0, 36, 1, 20, 1, -1);
    run("four packets", 1542, 0, 1542, 4, 20, 1, -1);
    run("the only packet is refused: nothing to end", 36, 1, 0, 1, 60, 1, 0);
    run("the first of four refused", 1542, 1, 0, 1, 60, 1, 0);
    run("the third refused, ended with a short packet", 1542, 1, 1025, 4, 60, 4, -1, -1, 0, -1);
    run("... and the short packet refused twice", 1542, 1, 1025, 6, 120, 6, -1, -1, 0, 0, 0, -1);
    run("the short packet is never taken: ends in time", 1542, 1, 512, 22, 600, 2, -1, 0);
    run("taken, but reported late", 36, 0, 36, 1, 60, 1, 36 | LATE);
    run("the phone is gone", 36, -1, 0, 1, 20, 1, -2);
    g_closing = 1; run("closing", 36, -1, 0, 0, 20, 1, -1); g_closing = 0;
    late_abort = 1; run("the abort never ends: no further try", 36, -1, 0, 1, 2300, 1, 0); late_abort = 0;
    i = usb_xfer(&p, data, 36, 100, &actual) != EINVAL;
    printf("%s usb_xfer() is for reads only\n", i ? "FAIL" : "OK  ");
    bad += (int)i;
    puts(bad ? "USB SEND TEST FAILED" : "USB SEND TEST OK");
    return bad != 0;
}
