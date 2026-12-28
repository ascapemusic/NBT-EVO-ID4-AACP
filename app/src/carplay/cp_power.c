/* nbt_carplay: the iPhone is ours from the moment it shows up on USB, not the car's iPod software's.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Car 2026-12-16 (iPhone 17 Pro Max and 18 Pro, two cables): the iPhone left USB again and again, 0.6 s after every
 * arrival, for minutes, also with our service stopped. At each arrival the car's vdev-medialaunch (-O nbt) attaches,
 * selects the iPod configuration 2 and allows 500 mA and 500 mA more (vendor request 0x40). Of 100 arrivals where it
 * was first 77 ended like that, of 22 where we were first 9 (then still with a pause between our attachments).
 * It is the extra current that does it: with the request and 500 / 500 at every arrival from here too, the 17 Pro Max
 * left after every one of some 45 arrivals, also where we were first (sessions 34 to 36).
 * So: a connection of its own to the USB stack; a new iPhone is attached to at once and the attachment is kept
 * (vdev-medialaunch then gets "Resource busy" and leaves it alone) until cp_usb.c's attach() wants the iPhone.
 * Where the car was first, its extra current is taken back with the same request and 0 / 0 (both numbers are current
 * above the normal 500 mA, Linux apple-mfi-fastcharge.c). What the iPhone is offered over iAP2 is --power's.
 */
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/usbdi.h>
#include "cp.h"
#include "cp_clock.h"
#include "cp_usb.h"

enum { APPLE = 0x05ac, HOLD_TRY_MS = 1500, PRIORITY = 30 };

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_new;   /* with g_m: an arrival (power_guard_start) */
static usbd_device_instance_t g_last;
static unsigned g_arrivals;
static long long g_at;
static int g_there, g_early;   /* g_early: left within 2 s of its arrival, how often */
static volatile int g_end;
static int g_running;
static pthread_t g_thread;

static void inserted(struct usbd_connection* c, usbd_device_instance_t* d)
{
    (void)c;
    pthread_mutex_lock(&g_m);
    if (!g_there || g_last.devno != d->devno || g_last.path != d->path || g_last.generation != d->generation) {
        g_last = *d;
        ++g_arrivals;
        g_at = ms_now();
        g_there = 1;
        pthread_cond_signal(&g_new);
    }
    pthread_mutex_unlock(&g_m);
}

static void removed(struct usbd_connection* c, usbd_device_instance_t* d)
{
    (void)c;
    pthread_mutex_lock(&g_m);
    if (g_there && g_last.devno == d->devno && g_last.path == d->path) {
        g_there = 0;
        if (ms_now() - g_at < 2000)
            ++g_early;
    }
    pthread_mutex_unlock(&g_m);
}

static pthread_mutex_t g_hm = PTHREAD_MUTEX_INITIALIZER;   /* g_held, g_let_go; taken before g_m, never inside it */
static struct usbd_device* g_held;
static unsigned g_let_go;   /* the arrival cp_usb.c has taken over: not held any more */

/* To compare in the car: a file power.request in the working folder, "VALUE INDEX" = that request at every arrival,
 * "none" = never; without the file 0 and 0 (no more than the normal 500 mA) where the car was first */
static int g_extra = -1, g_value, g_index;   /* g_extra: 1 always, 0 never, -1 where the car was first */

static int extra_current(struct usbd_device* dev)
{
    struct usbd_desc_node* node;
    usbd_descriptors_t* desc = usbd_parse_descriptors(dev, 0, USB_DESC_DEVICE, 0, &node);
    struct usbd_pipe* pipe = 0;
    struct usbd_urb* urb = usbd_alloc_urb(0);
    int rc = ENODEV;
    if (desc && urb && (rc = usbd_open_pipe(dev, desc, &pipe)) == EOK) {
        usbd_setup_vendor(urb, URB_DIR_NONE, 0x40, USB_TYPE_VENDOR | USB_RECIPIENT_DEVICE, (uint16_t)g_value, (uint16_t)g_index, 0, 0);
        rc = usbd_io(urb, pipe, 0, 0, 500);
    }
    if (pipe)
        usbd_close_pipe(pipe);
    if (urb)
        usbd_free_urb(urb);
    return rc;
}

/* cp_usb.c is about to attach itself: the iPhone that is there now is let go and not taken again */
void power_guard_release(void)
{
    pthread_mutex_lock(&g_hm);
    pthread_mutex_lock(&g_m);
    g_let_go = g_arrivals;
    pthread_mutex_unlock(&g_m);
    if (g_held)
        usbd_detach(g_held);
    g_held = 0;
    pthread_mutex_unlock(&g_hm);
}

static void* guard(void* arg)
{
    static usbd_funcs_t funcs;
    static usbd_device_ident_t ident;
    usbd_connect_parm_t parm;
    struct usbd_connection* c = 0;
    unsigned seen = 0, said = 0;
    FILE* f = fopen("power.request", "r");
    (void)arg;
    if (f) {
        int v, x;
        g_extra = fscanf(f, "%d %d", &v, &x) == 2 && v >= 0 && v <= 500 && x >= 0 && x <= 500;
        if (g_extra) {
            g_value = v;
            g_index = x;
        }
        fclose(f);
        if (g_extra)
            say("hold: extra current for the iPhone: %d / %d mA (power.request)", g_value, g_index);
        else
            say("hold: the extra current is left as the car sets it (power.request)");
    }
    memset(&parm, 0, sizeof(parm));
    ident.vendor = APPLE;
    ident.device = ident.dclass = ident.subclass = ident.protocol = USBD_CONNECT_WILDCARD;
    funcs.nentries = _USBDI_NFUNCS;
    funcs.insertion = inserted;
    funcs.removal = removed;
    parm.vusb = USB_VERSION;
    parm.vusbd = USBD_VERSION;
    parm.ident = &ident;
    parm.funcs = &funcs;
    parm.connect_wait = 1;
    parm.evtprio = PRIORITY;   /* to be there before vdev-medialaunch */
    if (usbd_connect(&parm, &c) != EOK) {
        say("hold: no connection to the USB stack");
        return 0;
    }
    while (!g_end) {
        usbd_device_instance_t d;
        unsigned n, busy = 0;
        int rc = ENODEV, here = 1, early, extra = EOK;
        long long at;
        pthread_mutex_lock(&g_m);
        if (g_arrivals == seen) {
            struct timespec t;
            deadline_mono(&t, 100);
            pthread_cond_timedwait(&g_new, &g_m, &t);
        }
        n = g_arrivals;
        d = g_last;
        at = g_at;
        pthread_mutex_unlock(&g_m);
        if (n == seen)
            continue;
        seen = n;
        while (!g_end && here && ms_now() - at < HOLD_TRY_MS) {
            pthread_mutex_lock(&g_hm);
            if (g_let_go == n) {
                pthread_mutex_unlock(&g_hm);
                break;
            }
            if (g_held)   /* the one before, gone meanwhile */
                usbd_detach(g_held);
            g_held = 0;
            rc = usbd_attach(c, &d, 0, &g_held);
            if (rc != EOK)
                g_held = 0;
            else if (g_extra > 0 || (g_extra < 0 && busy))
                extra = extra_current(g_held);
            pthread_mutex_unlock(&g_hm);
            if (rc == EOK)
                break;
            busy += rc == EBUSY;
            usleep(1000);
            pthread_mutex_lock(&g_m);
            here = g_there && g_arrivals == n;
            pthread_mutex_unlock(&g_m);
        }
        pthread_mutex_lock(&g_m);
        early = g_early;
        pthread_mutex_unlock(&g_m);
        if (said++ < 20)
            say("hold: device %u configuration %u: %s after %lld ms, %s%s%s; left early so far: %d", (unsigned)d.devno,
                (unsigned)d.config, rc == EOK ? "ours" : strerror(rc), ms_now() - at,
                busy ? "the car's iPod software was first" : "we were first",
                rc == EOK ? ", request: " : "", rc == EOK ? strerror(extra) : "", early);
    }
    power_guard_release();
    usbd_disconnect(c);
    return 0;
}

void power_guard_stop(void)
{
    if (!g_running)
        return;
    g_running = 0;
    g_end = 1;
    pthread_join(g_thread, 0);   /* at most one request (0.5 s): none with a time limit may be left in the stack */
}

void power_guard_start(void)
{
    if (access("hold.off", F_OK) == 0) {   /* to compare in the car: no second connection to the USB stack at all */
        say("hold: off (hold.off)");
        return;
    }
    if (!g_running) {
        static int made;
        if (!made++)
            cond_init_mono(&g_new);
    }
    if (!g_running && pthread_create(&g_thread, 0, guard, 0) == 0) {
        struct sched_param sp;
        int policy;
        g_running = 1;
        if (pthread_getschedparam(g_thread, &policy, &sp) == 0) {
            sp.sched_priority = PRIORITY;   /* it only waits and attaches */
            pthread_setschedparam(g_thread, SCHED_RR, &sp);
        }
        atexit(power_guard_stop);
    }
}
