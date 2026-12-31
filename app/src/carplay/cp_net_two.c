/* nbt-carplay on iDrive 4: one program for all ways to the iPhone. Wireless over the car's hotspot: the car's own sockets
 * (cp_net_posix.c); by cable: lwIP on the iPhone's USB network (cp_net_lwip.c); wireless over a USB Wi-Fi stick: another lwIP
 * with other settings on nbt-wifi's network (cp_net_lwip.c once more, cp_wifi.c). Chosen once, before net_init.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "cp.h"

static int g_cable, g_stick;

void net_use_cable(void)
{
    g_cable = 1;
}

void net_use_stick(void)
{
    g_stick = 1;
}

#define TWO(type, f, params, args)    \
    type posix_##f params;            \
    type lwip_##f params;             \
    type stick_##f params;            \
    type f params                     \
    {                                 \
        if (g_stick)                  \
            return stick_##f args;    \
        return g_cable ? lwip_##f args : posix_##f args; \
    }

TWO(int, net_init, (void), ())
TWO(int, net_tcp_listen, (unsigned short port, unsigned short* bound), (port, bound))
TWO(int, net_accept, (int s, struct net_addr* peer, int ms), (s, peer, ms))
TWO(int, net_recv, (int s, void* b, int n, int ms), (s, b, n, ms))
TWO(int, net_recv_all, (int s, void* b, int n, int ms), (s, b, n, ms))
TWO(int, net_send, (int s, const void* b, int n), (s, b, n))
TWO(int, net_udp, (unsigned short port, unsigned short* bound), (port, bound))
TWO(int, net_recvfrom, (int s, void* b, int n, int ms, struct net_addr* from), (s, b, n, ms, from))
TWO(int, net_sendto, (int s, const void* b, int n, const struct net_addr* to), (s, b, n, to))
TWO(int, net_peer, (int s, struct net_addr* a), (s, a))
TWO(const char*, net_text, (const struct net_addr* a, char* buf, unsigned size), (a, buf, size))

int posix_net_udp_in(int control, unsigned short* bound);
int net_udp_in(int control, unsigned short* bound)
{
    return g_stick ? stick_net_udp(0, bound) : g_cable ? lwip_net_udp(0, bound) : posix_net_udp_in(control, bound);
}

void posix_net_udp_claim(int s, const struct net_addr* from);
void net_udp_claim(int s, const struct net_addr* from)
{
    if (!g_cable && !g_stick)
        posix_net_udp_claim(s, from);
}

void posix_net_listen_stop(int s);
void net_listen_stop(int s)
{
    if (!g_cable && !g_stick)   /* the others have a port for each listener */
        posix_net_listen_stop(s);
}

void posix_net_listen_only(int s, const struct net_addr* who);
void net_listen_only(int s, const struct net_addr* who)
{
    if (!g_cable && !g_stick)
        posix_net_listen_only(s, who);
}

void posix_net_listen_kind(int s, int kind, net_mine_fn mine, const unsigned char key[32]);
void net_listen_kind(int s, int kind, net_mine_fn mine, const unsigned char key[32])
{
    if (!g_cable && !g_stick)
        posix_net_listen_kind(s, kind, mine, key);
}

void posix_net_set_send_timeout(int s, int ms);
void lwip_net_set_send_timeout(int s, int ms);
void stick_net_set_send_timeout(int s, int ms);
void net_set_send_timeout(int s, int ms)
{
    if (g_stick)
        stick_net_set_send_timeout(s, ms);
    else if (g_cable)
        lwip_net_set_send_timeout(s, ms);
    else
        posix_net_set_send_timeout(s, ms);
}

void posix_net_close(int s);
void lwip_net_close(int s);
void stick_net_close(int s);
void net_close(int s)
{
    if (g_stick)
        stick_net_close(s);
    else if (g_cable)
        lwip_net_close(s);
    else
        posix_net_close(s);
}

int net_same_ip(const struct net_addr* a, const struct net_addr* b)
{
    return a->v4 == b->v4 && !memcmp(a->ip, b->ip, a->v4 ? 4 : 16);
}

int net_accept_from(int s, const struct net_addr* who, struct net_addr* peer, int timeout_ms)
{
    const int c = net_accept(s, peer, timeout_ms);
    if (c < 0 || net_same_ip(peer, who))
        return c;
    say("net: a connection from another device: closed");
    net_close(c);
    return -2;
}
