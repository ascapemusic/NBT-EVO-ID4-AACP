/* nbt-carplay on iDrive 4: one program for both ways to the iPhone. Wireless: the car's own sockets (cp_net_posix.c); by
 * cable: lwIP on the iPhone's USB network (cp_net_lwip.c). Chosen once, before net_init.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "cp.h"

static int g_cable;

void net_use_cable(void)
{
    g_cable = 1;
}

#define TWO(type, f, params, args)    \
    type posix_##f params;            \
    type lwip_##f params;             \
    type f params                     \
    {                                 \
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
    return g_cable ? lwip_net_udp(0, bound) : posix_net_udp_in(control, bound);
}

void posix_net_udp_claim(int s, const struct net_addr* from);
void net_udp_claim(int s, const struct net_addr* from)
{
    if (!g_cable)
        posix_net_udp_claim(s, from);
}

void posix_net_set_send_timeout(int s, int ms);
void lwip_net_set_send_timeout(int s, int ms);
void net_set_send_timeout(int s, int ms)
{
    if (g_cable)
        lwip_net_set_send_timeout(s, ms);
    else
        posix_net_set_send_timeout(s, ms);
}

void posix_net_close(int s);
void lwip_net_close(int s);
void net_close(int s)
{
    if (g_cable)
        lwip_net_close(s);
    else
        posix_net_close(s);
}
