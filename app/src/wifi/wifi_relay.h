/* nbt-wifi on iDrive 4: Android Auto over the stick's network. The phone's TCP connection to our port 8100 ends here, in a
 * small lwIP of this program, and its bytes go on to nbt-aad on 127.0.0.1:8100, both ways. Everything else on the network is
 * CarPlay's and goes over the link (wifi_link.h) to nbt-carplay, which has an lwIP of its own with the same addresses.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef NBT_WIFI_RELAY_H
#define NBT_WIFI_RELAY_H

#define RELAY_PORT 8100   /* Android Auto's, as over the car's hotspot (aa.sh, NBT_AA_PORT) */

/* whose is an Ethernet frame from the phone? ARP is both's: each program has to know the phone's address, and two same answers
 * do no harm. A ping is ours, as this program is always there. */
enum { FRAME_RELAY = 1, FRAME_CARPLAY = 2 };
static inline int frame_for(const unsigned char* f, unsigned n, unsigned port)
{
    unsigned type, ihl;
    if (n < 14)
        return 0;
    type = (unsigned)f[12] << 8 | f[13];
    if (type == 0x0806)
        return FRAME_RELAY | FRAME_CARPLAY;
    if (type != 0x0800 || n < 14 + 20)
        return FRAME_CARPLAY;
    ihl = (f[14] & 15u) * 4;
    if (ihl < 20 || n < 14 + ihl + 8 || (((unsigned)f[20] & 0x1f) << 8 | f[21]) != 0)   /* a later fragment: UDP, CarPlay's */
        return FRAME_CARPLAY;
    if (f[23] == 6 && ((unsigned)f[14 + ihl + 2] << 8 | f[14 + ihl + 3]) == port)
        return FRAME_RELAY;
    if (f[23] == 1 && f[14 + ihl] == 8)
        return FRAME_RELAY;
    return FRAME_CARPLAY;
}

/* send: one Ethernet frame to the phone (called on lwIP's thread). car_port: nbt-aad's on 127.0.0.1. 0, -1 */
int relay_start(unsigned port, unsigned car_port, void (*send)(const unsigned char* f, unsigned n));
void relay_up(const unsigned char mac[6], const unsigned char ip[4], const unsigned char mask[4]);
void relay_down(void);   /* no network any more: the connections end */
void relay_frame(const unsigned char* f, unsigned n);   /* from the phone; never waits */

/* wifi_relay_car.c: nbt-aad's side, with the car's own sockets (their headers do not mix with lwIP's) */
int car_connect(unsigned port);                             /* a socket, -1 */
int car_read(int s, unsigned char* b, unsigned n);          /* bytes, 0 = closed, -1 = an error, -2 = nothing for 0.5 s */
int car_write(int s, const unsigned char* b, unsigned n);   /* 0, -1 */
void car_end(int s);                                        /* both ways; a read on another thread ends */
void car_close(int s);
/* the link between this program and nbt-carplay */
int loop_listen(unsigned port);
int loop_connect(unsigned port);
void loop_tune(int s);   /* nothing waits to be sent with more; not for our children */

#endif
