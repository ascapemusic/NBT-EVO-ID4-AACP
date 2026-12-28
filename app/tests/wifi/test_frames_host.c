/* PC test: whose is a frame from the phone (wifi_relay.h), and the iPhone's address from its own packets (cp_station.h).
 * SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <string.h>
#include "cp_station.h"
#include "wifi_relay.h"
static int bad, all;
static void ok(const char* n, int v) { ++all; if (!v) { ++bad; printf("FAIL %s\n", n); } }

static unsigned char F[128];
static int whose(unsigned type, unsigned ihl, unsigned proto, unsigned frag, unsigned port, unsigned n)
{
    memset(F, 0, sizeof(F));
    F[12] = (unsigned char)(type >> 8); F[13] = (unsigned char)type;
    F[14] = (unsigned char)(0x40 | ihl); F[20] = (unsigned char)(frag >> 8); F[21] = (unsigned char)frag; F[23] = (unsigned char)proto;
    F[14 + ihl * 4] = proto == 1 ? (unsigned char)port : 0xc0;
    if (proto != 1) { F[14 + ihl * 4 + 2] = (unsigned char)(port >> 8); F[14 + ihl * 4 + 3] = (unsigned char)port; }
    return frame_for(F, n, RELAY_PORT);
}

static const unsigned char PHONE[6] = {0x5a, 1, 2, 3, 4, 5}, OTHER[6] = {0x5a, 1, 2, 3, 4, 6}, OURS[4] = {192, 168, 105, 1}, MASK[4] = {255, 255, 255, 0};
static int look(const unsigned char* mac, int type, int a, int b, int c, int d, unsigned n, unsigned char ip[4])
{
    unsigned char f[64], *s;
    memset(f, 0, sizeof(f));
    memcpy(f + 6, mac, 6);
    f[12] = 8; f[13] = (unsigned char)type;
    s = f + (type == 6 ? 28 : 26);
    s[0] = (unsigned char)a; s[1] = (unsigned char)b; s[2] = (unsigned char)c; s[3] = (unsigned char)d;
    memset(ip, 0, 4);
    return station_sender(f, n, PHONE, OURS, MASK, ip);
}

int main(void)
{
    unsigned char ip[4];
    ok("ARP: both", whose(0x0806, 5, 0, 0, 0, 42) == (FRAME_RELAY | FRAME_CARPLAY));
    ok("TCP to 8100: Android Auto", whose(0x0800, 5, 6, 0x4000, 8100, 60) == FRAME_RELAY);
    ok("... with IP options", whose(0x0800, 7, 6, 0, 8100, 70) == FRAME_RELAY);
    ok("TCP to 7000 and a random port: CarPlay", whose(0x0800, 5, 6, 0, 7000, 60) == FRAME_CARPLAY && whose(0x0800, 5, 6, 0, 49152, 60) == FRAME_CARPLAY);
    ok("UDP to 8100: CarPlay", whose(0x0800, 5, 17, 0, 8100, 60) == FRAME_CARPLAY);
    ok("a later fragment: CarPlay", whose(0x0800, 5, 6, 100, 8100, 60) == FRAME_CARPLAY);
    ok("a ping: answered once", whose(0x0800, 5, 1, 0, 8, 60) == FRAME_RELAY);
    ok("a ping's answer, other ICMP: CarPlay", whose(0x0800, 5, 1, 0, 0, 60) == FRAME_CARPLAY && whose(0x0800, 5, 1, 0, 3, 60) == FRAME_CARPLAY);
    ok("IPv6: CarPlay", whose(0x86dd, 5, 6, 0, 8100, 80) == FRAME_CARPLAY);
    ok("too short", frame_for(F, 13, 8100) == 0 && whose(0x0800, 5, 6, 0, 8100, 30) == FRAME_CARPLAY && whose(0x0800, 15, 6, 0, 8100, 60) == FRAME_CARPLAY);
    ok("a header length that is none", whose(0x0800, 2, 6, 0, 8100, 60) == FRAME_CARPLAY);
    ok("an mDNS question over IPv4", look(PHONE, 0, 192, 168, 105, 10, 60, ip) && ip[0] == 192 && ip[3] == 10);
    ok("ARP", look(PHONE, 6, 192, 168, 105, 11, 42, ip) && ip[3] == 11);
    ok("an ARP probe has no address", !look(PHONE, 6, 0, 0, 0, 0, 42, ip) && !ip[0]);
    ok("DHCP discover from 0.0.0.0", !look(PHONE, 0, 0, 0, 0, 0, 60, ip));
    ok("an address of another network", !look(PHONE, 0, 169, 254, 3, 4, 60, ip) && !look(PHONE, 0, 192, 168, 1, 10, 60, ip));
    ok("our own address", !look(PHONE, 6, 192, 168, 105, 1, 42, ip));
    ok("the network's address", !look(PHONE, 6, 192, 168, 105, 0, 42, ip));
    ok("another device", !look(OTHER, 0, 192, 168, 105, 10, 60, ip));
    ok("IPv6 has none", !look(PHONE, 0xdd, 192, 168, 105, 10, 60, ip));
    ok("too short for an address", !look(PHONE, 6, 192, 168, 105, 10, 33, ip));
    printf("frames: %d checks, %d failed\n", all, bad);
    return bad != 0;
}
