/* nbt_wifi: the USB Wi-Fi stick on the car's USB port (QNX usbdi): finding it, its registers (vendor request 0x05),
 * its bulk pipes.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 */
#ifndef NBT_WIFI_USB_H
#define NBT_WIFI_USB_H

struct wusb;

struct wusb_id {
    unsigned vendor, product;
    const char* name;
    int rtw88;   /* the chip (wifi_ids.h): 0 = FreeBSD's rtwn (rtwn/), else Linux's rtw88 (rtw88/) with that chip */
};
extern struct wusb_id WUSB_IDS[];   /* the sticks nbt_wifi drives (nbt_wifi.c) */

int wusb_start(void);            /* connect to the USB stack: 0, -1 */
void wusb_stop(void);
/* a known stick is plugged in (at least one of its interfaces was reported): its table entry, else 0 */
const struct wusb_id* wusb_present(void);
/* attach to it, its pipes: 0 = none (logged) */
struct wusb* wusb_open(void);
int wusb_gone(const struct wusb* u);   /* unplugged (or a transfer found it gone) */
int wusb_wedged(const struct wusb* u); /* a bulk-out abort did not end, or the stick hangs (wifi_usb.c): must reset */
void wusb_give_up(struct wusb* u);     /* its driver has given it up and does nothing any more: as if it hangs */
void wusb_stopping(void);              /* the program ends (from a signal handler): a silent stick is not waited for long */
unsigned wusb_nout(const struct wusb* u);   /* bulk-out pipes */
unsigned wusb_nin(const struct wusb* u);    /* bulk-in pipes (up to 4) */
unsigned wusb_ep(const struct wusb* u, int in, unsigned i);   /* bulk pipe i's endpoint address, in descriptor order */
/* a vendor control request (type: bmRequestType, 0x80 = in), up to 4096 bytes: bytes moved, else -errno (-ENXIO: gone) */
int wusb_ctrl(struct wusb* u, unsigned type, unsigned request, unsigned value, unsigned index, void* buf, unsigned n,
              unsigned ms);
/* the registers: n bytes at addr; 0, or an errno (ENXIO: the stick is gone) */
int wusb_reg(struct wusb* u, int in, unsigned addr, void* buf, unsigned n);
/* one buffer to bulk-out pipe i (0 .. wusb_nout - 1), waiting at most ms: 0, else an errno */
int wusb_out(struct wusb* u, unsigned i, const void* buf, unsigned n, unsigned ms);
/* one bulk-in transfer: bytes into buf (up to n), 0 = nothing within ms, -1 = an error / gone */
int wusb_in(struct wusb* u, void* buf, unsigned n, unsigned ms);
int wusb_in_pipe(struct wusb* u, unsigned i, void* buf, unsigned n, unsigned ms);   /* the same on bulk-in pipe i */
/* a stick that shows itself as a CD with its driver: the SCSI commands "medium may be removed" and "eject", as usb_modeswitch's
 * StandardEject. 0 = sent: the stick goes and comes back as a Wi-Fi stick. -1: could not be opened (BMW's drive program holds it) */
int wusb_eject(void);
int wusb_close(struct wusb* u);    /* every transfer ended, then detached; returns transfers still left (> 0) */
void wusb_spin_us(unsigned us);    /* a short busy wait (rtwn_delay) */

#endif
