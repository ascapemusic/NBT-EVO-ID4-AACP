/* nbt_carplay: the iPhone on the car's USB port (QNX usbdi).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#ifndef NBT_CARPLAY_USB_H
#define NBT_CARPLAY_USB_H

#include <pthread.h>

struct usbd_connection;
struct usbd_device;
struct usbd_pipe;
struct usbd_urb;

/* one bulk pipe with its own transfer, buffer and completion (one thread at a time per pipe) */
struct usb_pipe {
    unsigned packet;   /* the largest packet: 512, or 64 on a slow link (12 Mbit/s) */
    unsigned max_in;   /* the most one read asks the stack for (0: size), see usb_fs_read */
    struct usbd_pipe* pipe;
    struct usbd_urb* urb;
    unsigned char* buf;
    unsigned size;
    int in, interrupt;
    pthread_mutex_t m;
    pthread_cond_t c;
    int done;
    int pending;   /* a transfer is with the USB stack (a read that timed out here stays there for the next call) */
    unsigned status, actual;
};

struct usb {
    struct usbd_connection* conn;
    struct usbd_device *mux_dev, *ncm_dev, *ncm_ctrl_dev;
    struct usb_pipe mux_in, mux_out, ncm_in, ncm_out, ncm_int;
    unsigned cfg, mux_ifc, ncm_ctrl, ncm_data, ncm_alt;
    unsigned ntb_in;   /* the largest NTB the iPhone sends us (our read size) */
    int have_int;      /* ncm_int: the NCM function's notifications */
    unsigned char mac[6];
    int have_mac;
};

int usb_open(struct usb* u, unsigned wait_s);   /* the iPhone in its CarPlay configuration, pipes open */
/* one read (the pipe's status in p->status): up to n bytes into data; *actual: bytes moved. 0 = done, ETIMEDOUT, other */
int usb_xfer(struct usb_pipe* p, void* data, unsigned n, unsigned ms, unsigned* actual);
/* a message out, packet by packet: 0 = taken, 1 = refused (nothing of it counts: what the iPhone had of it was ended with
 * a short packet), -1 = the pipe failed. A refused message must be sent again with other bytes, see cp_usb.c. */
int usb_send(struct usb_pipe* p, const unsigned char* data, unsigned n);
extern unsigned long long g_out_sent, g_out_refused;
int usb_gone(void);                             /* the iPhone was unplugged */
void usb_close(struct usb* u);

/* Reads on a slow link (a car, 2026-12-17): an iPhone that fails to start at high speed
 * comes up on the slow companion controller (packets of 64 bytes). There a read of 16384 or 18432 bytes is more than one
 * transfer descriptor; a short packet ends the first one while the others stay queued and take the start of the iPhone's
 * next transfer, which nobody gets. So no read asks for more than 4096 bytes there. High speed stays as it was. */
static inline unsigned usb_fs_read(unsigned packet, unsigned n)
{
    return packet && packet < 512 && n > 4096 ? 4096 : n;
}
void usb_reset_at_close(void);                  /* ... and its port is reset then (it takes nothing any more) */
/* takes every iPhone that shows up before the car's iPod software does, and holds it until attach() wants it (cp_power.c) */
void power_guard_start(void);
void power_guard_release(void);
void power_guard_stop(void);

#endif
