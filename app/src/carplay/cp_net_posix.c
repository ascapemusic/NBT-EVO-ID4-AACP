/* nbt_carplay host tests: the cp_net interface on the host's own sockets (IPv4 loopback), so the AirPlay part can be
 * tested on a PC against a test client (tests/carplay_test.py). On iDrive 4 also the car's: wireless CarPlay comes in over
 * the hotspot (IPv4), where io-pkt's sockets do.
 * One port for everything (net_share_port): iDrive 4's firewall lets the hotspot in on TCP 80, 8082 and 8100 only, and it
 * stays as it is. net_tcp_listen(0) then gives a place in a waiting list and the main port's number; the main listener
 * sorts what comes: a connection that starts with a request line is a control connection, any other one belongs to the
 * oldest place nobody has come to yet (the iPhone opens the event connection, then the screen's). A place that knows its
 * connection by a key (net_listen_kind) gets that one and no other, whichever comes first.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef CP_NET_TWO   /* iDrive 4: next to the other one, cp_net_two.c picks */
#define CP_NET_NAME(f) posix_##f
#include "cp_net_two.h"
#endif
#include "cp.h"
#include "cp_clock.h"

#define MAX_SOCKETS 1024
static int g_send_ms[MAX_SOCKETS];   /* net_set_send_timeout: the limit for one net_send (0 = none) */

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0   /* QNX: SIGPIPE is ignored (main) */
#endif

static unsigned g_bind = 0x7f000001;   /* INADDR_LOOPBACK */

int net_bind_to(const char* ipv4)
{
    struct in_addr a;
    if (inet_pton(AF_INET, ipv4, &a) != 1)
        return -1;
    g_bind = ntohl(a.s_addr);
    return 0;
}

/* ---- one port for everything ---- */

/* PLACES: one for the event connection of each open connection (cp_airplay.c, SESSIONS_MAX), kept until it has ended, the
 * picture's and the data link's (cp_iap2_air.c) */
enum { PLACE = 1 << 20, PLACES = 10, QUIET_MS = 400, LATER = 4, LATER_MS = 30000, UPLACE = 1 << 21, UPLACES = 8, UQUEUE = 64, UPACKET = 2048 };
static pthread_mutex_t g_pm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_pc;   /* net_init */
static struct {
    unsigned order;   /* 0 = free */
    int fd;           /* the connection that came, -1 = none yet, -2 = handed over, -3 = waits no more */
    struct net_addr peer, only;   /* only: net_listen_only; port 0 = anybody (its port itself does not count) */
    int kind;         /* net_listen_kind */
    net_mine_fn mine;
    unsigned char key[32];
} g_place[PLACES];
static unsigned g_order;
static int g_share, g_main = -1;
static unsigned short g_main_port;

void net_share_port(int on)
{
    g_share = on;
}

static int place_open(unsigned short* bound)
{
    int i, r = -1;
    pthread_mutex_lock(&g_pm);
    for (i = 0; i < PLACES && r < 0; ++i)
        if (!g_place[i].order) {
            g_place[i].order = ++g_order;
            g_place[i].fd = -1;
            g_place[i].only.port = 0;
            g_place[i].kind = NET_QUIET;
            r = PLACE + i;
        }
    pthread_mutex_unlock(&g_pm);
    if (r >= 0 && bound)
        *bound = g_main_port;
    return r;
}

static int place_accept(int p, struct net_addr* peer, int timeout_ms)
{
    const int i = p - PLACE;
    const long long end = ms_now() + timeout_ms;
    int r = -2;
    pthread_mutex_lock(&g_pm);
    while ((g_place[i].fd == -1 || g_place[i].fd == -2) && ms_now() < end) {   /* -2: nobody comes any more, but no caller may spin on it */
        struct timespec t;
        deadline_mono(&t, 100);
        pthread_cond_timedwait(&g_pc, &g_pm, &t);
    }
    if (g_place[i].fd == -3)
        r = -1;
    if (g_place[i].fd >= 0) {
        r = g_place[i].fd;
        if (peer)
            *peer = g_place[i].peer;
        g_place[i].fd = -2;
    }
    pthread_mutex_unlock(&g_pm);
    return r;
}

static void place_close(int p)
{
    const int i = p - PLACE;
    pthread_mutex_lock(&g_pm);
    if (g_place[i].fd >= 0)
        close(g_place[i].fd);
    g_place[i].order = 0;
    pthread_mutex_unlock(&g_pm);
}

/* cp.h */
void net_listen_stop(int s)
{
    if (s < PLACE || s >= PLACE + PLACES)
        return;
    pthread_mutex_lock(&g_pm);
    if (g_place[s - PLACE].fd == -1)
        g_place[s - PLACE].fd = -3;
    pthread_cond_broadcast(&g_pc);
    pthread_mutex_unlock(&g_pm);
}

/* cp.h */
void net_listen_only(int s, const struct net_addr* who)
{
    if (s < PLACE || s >= PLACE + PLACES)
        return;
    pthread_mutex_lock(&g_pm);
    g_place[s - PLACE].only = *who;
    g_place[s - PLACE].only.port = 1;
    if (g_place[s - PLACE].fd >= 0 && memcmp(g_place[s - PLACE].peer.ip, who->ip, 4)) {   /* another device was faster */
        close(g_place[s - PLACE].fd);
        g_place[s - PLACE].fd = -1;
    }
    pthread_mutex_unlock(&g_pm);
}

/* cp.h */
void net_listen_kind(int s, int kind, net_mine_fn mine, const unsigned char key[32])
{
    if (s < PLACE || s >= PLACE + PLACES)
        return;
    pthread_mutex_lock(&g_pm);
    g_place[s - PLACE].kind = kind;
    g_place[s - PLACE].mine = mine;
    if (key)
        memcpy(g_place[s - PLACE].key, key, 32);
    pthread_mutex_unlock(&g_pm);
}

static int place_waiting(const struct net_addr* from, int sealed)
{
    int i, best = -1;
    for (i = 0; i < PLACES; ++i)
        if (g_place[i].order && g_place[i].fd == -1 && (g_place[i].kind == NET_SEALED) == sealed && (!g_place[i].only.port || !memcmp(g_place[i].only.ip, from->ip, 4)) && (best < 0 || g_place[i].order < g_place[best].order))
            best = i;
    return best;
}

/* ---- whose a connection on the main port is (the listening thread only) ---- */

enum { CONTROL_ONE = -1, NOT_CLEAR = -2 };
static struct {
    int on, fd;
    struct net_addr from;
    long long since;
} g_later[LATER];   /* not clear yet */

/* a place, or one of the two above. What it has sent is looked at, not taken */
static int place_of(int c, const struct net_addr* from)
{
    static const char* const starts[] = {"GET ", "POST", "SETU", "RECO", "TEAR", "OPTI", "FLUS", "SET_", "GET_", "PUT "};
    static unsigned char b[0x4000 + 18];
    unsigned char key[32];
    net_mine_fn mine = 0;
    int plain, sealed, kind = 0, n;
    unsigned k;
    pthread_mutex_lock(&g_pm);
    plain = place_waiting(from, 0);
    sealed = place_waiting(from, 1);
    if (plain >= 0)
        kind = g_place[plain].kind;
    if (sealed >= 0) {
        mine = g_place[sealed].mine;
        memcpy(key, g_place[sealed].key, 32);
    }
    pthread_mutex_unlock(&g_pm);
    if (plain < 0 && sealed < 0)
        return CONTROL_ONE;
    n = (int)recv(c, b, sizeof(b), MSG_PEEK | MSG_DONTWAIT);
    if (!n || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
        return CONTROL_ONE;   /* closed before it said anything: it is not to take the place of the one still to come */
    for (k = 0; n >= 4 && k < sizeof(starts) / sizeof(starts[0]); ++k)
        if (!memcmp(b, starts[k], 4))
            return CONTROL_ONE;
    if (n > 0 && sealed >= 0) {
        const int r = mine(key, b, (unsigned)n);
        if (r)
            return r > 0 ? sealed : NOT_CLEAR;
    }
    if (n > 0)
        return plain >= 0 ? plain : CONTROL_ONE;
    if (plain >= 0 && sealed >= 0 && kind != NET_QUIET)   /* silent: either of them */
        return NOT_CLEAR;
    return plain >= 0 ? plain : sealed;   /* silent: the event connection, where we speak first */
}

static int place_give(int i, int c, const struct net_addr* from)
{
    int r = 0;
    pthread_mutex_lock(&g_pm);
    if (g_place[i].order && g_place[i].fd == -1) {   /* it may have been closed meanwhile */
        g_place[i].fd = c;
        g_place[i].peer = *from;
        pthread_cond_broadcast(&g_pc);
        r = 1;
    }
    pthread_mutex_unlock(&g_pm);
    return r;
}

/* a connection on the main port: 1 = it went to a place, or waits for that; 0 = a control connection */
static int place_take(int c, const struct net_addr* from)
{
    struct pollfd f;
    int i, waited;
    pthread_mutex_lock(&g_pm);
    waited = place_waiting(from, 0) >= 0 || place_waiting(from, 1) >= 0;
    pthread_mutex_unlock(&g_pm);
    if (!waited)
        return 0;
    f.fd = c;
    f.events = POLLIN;
    poll(&f, 1, QUIET_MS);
    i = place_of(c, from);
    if (i >= 0)
        return place_give(i, c, from);
    if (i == NOT_CLEAR)
        for (i = 0; i < LATER; ++i)
            if (!g_later[i].on) {
                g_later[i].on = 1;
                g_later[i].fd = c;
                g_later[i].from = *from;
                g_later[i].since = ms_now();
                return 1;
            }
    return 0;
}

/* those that were not clear: a control connection among them, or -1. *left: how many still wait */
static int later_look(struct net_addr* peer, int* left)
{
    int i, r = -1;
    *left = 0;
    for (i = 0; i < LATER; ++i) {
        int p;
        if (!g_later[i].on)
            continue;
        p = place_of(g_later[i].fd, &g_later[i].from);
        if (p >= 0 && place_give(p, g_later[i].fd, &g_later[i].from)) {
            g_later[i].on = 0;
            continue;
        }
        if (p == CONTROL_ONE && r < 0) {
            r = g_later[i].fd;
            if (peer)
                *peer = g_later[i].from;
            g_later[i].on = 0;
            continue;
        }
        if (ms_now() - g_later[i].since > LATER_MS) {   /* the picture rather than nobody */
            pthread_mutex_lock(&g_pm);
            p = place_waiting(&g_later[i].from, 0);
            pthread_mutex_unlock(&g_pm);
            if (p < 0 || !place_give(p, g_later[i].fd, &g_later[i].from))
                close(g_later[i].fd);
            g_later[i].on = 0;
            continue;
        }
        ++*left;
    }
    return r;
}

/* ---- one UDP port for all the sound (cp.h net_share_udp) ---- */

struct upacket {
    int n;
    struct net_addr from;
    unsigned char b[UPACKET];
};
static pthread_mutex_t g_um = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_uc;   /* net_init */
static struct {
    int open, control;
    struct net_addr owner;   /* port 0: not claimed yet */
    struct upacket* q;
    unsigned rd, count;
} g_up[UPLACES];
static int g_udp = -1;
static unsigned short g_udp_port;

static int same_addr(const struct net_addr* a, const struct net_addr* b)
{
    return a->port == b->port && !memcmp(a->ip, b->ip, 4);
}

static void uplace_deliver(const unsigned char* b, int n, const struct net_addr* from)
{
    /* RTCP's types, 84 to 87 here, are the control port's; the rest is sound */
    const int control = n >= 2 && (b[1] & 0x7f) >= 84 && (b[1] & 0x7f) <= 87;
    int i, known = 0;   /* from the sender of a stream: for that one, and for those that have not found theirs yet */
    pthread_mutex_lock(&g_um);
    for (i = 0; i < UPLACES; ++i)
        if (g_up[i].open && g_up[i].control == control && g_up[i].owner.port && same_addr(&g_up[i].owner, from))
            known = 1;
    for (i = 0; i < UPLACES; ++i) {
        struct upacket* p;
        if (!g_up[i].open || g_up[i].control != control)
            continue;
        if (g_up[i].owner.port && (known ? !same_addr(&g_up[i].owner, from) : memcmp(g_up[i].owner.ip, from->ip, 4) != 0))
            continue;   /* known, but not here; or from another device: its packets would push out the iPhone's */
        if (g_up[i].count == UQUEUE) {   /* full: the oldest goes */
            g_up[i].rd = (g_up[i].rd + 1) % UQUEUE;
            --g_up[i].count;
        }
        p = &g_up[i].q[(g_up[i].rd + g_up[i].count++) % UQUEUE];
        p->n = n;
        p->from = *from;
        memcpy(p->b, b, (size_t)n);
    }
    pthread_cond_broadcast(&g_uc);
    pthread_mutex_unlock(&g_um);
}

static int uplace_recv(int s, void* b, int n, int timeout_ms, struct net_addr* from)
{
    const int i = s - UPLACE;
    const long long end = ms_now() + timeout_ms;
    int r = -2;
    pthread_mutex_lock(&g_um);
    while (!g_up[i].count) {
        const long long left = end - ms_now();
        struct timespec t;
        if (left <= 0)
            break;
        deadline_mono(&t, (unsigned)(left < 50 ? left : 50));
        pthread_cond_timedwait(&g_uc, &g_um, &t);
    }
    if (g_up[i].count) {
        const struct upacket* p = &g_up[i].q[g_up[i].rd];
        r = p->n < n ? p->n : n;
        memcpy(b, p->b, (size_t)r);
        if (from)
            *from = p->from;
        g_up[i].rd = (g_up[i].rd + 1) % UQUEUE;
        --g_up[i].count;
    }
    pthread_mutex_unlock(&g_um);
    return r;
}

static void uplace_close(int s)
{
    const int i = s - UPLACE;
    pthread_mutex_lock(&g_um);
    free(g_up[i].q);
    memset(&g_up[i], 0, sizeof(g_up[i]));
    pthread_mutex_unlock(&g_um);
}

int net_udp_in(int control, unsigned short* bound)
{
    int i, r = -1;
    if (g_udp < 0)
        return net_udp(0, bound);
    pthread_mutex_lock(&g_um);
    for (i = 0; i < UPLACES && r < 0; ++i)
        if (!g_up[i].open && (g_up[i].q = (struct upacket*)malloc(UQUEUE * sizeof(struct upacket))) != 0) {
            g_up[i].open = 1;
            g_up[i].control = control;
            g_up[i].rd = g_up[i].count = 0;
            g_up[i].owner.port = 0;
            r = UPLACE + i;
        }
    pthread_mutex_unlock(&g_um);
    if (r >= 0 && bound)
        *bound = g_udp_port;
    return r;
}

void net_udp_claim(int s, const struct net_addr* from)
{
    if (s < UPLACE)
        return;
    pthread_mutex_lock(&g_um);
    g_up[s - UPLACE].owner = *from;
    pthread_mutex_unlock(&g_um);
}

static void* udp_thread(void* arg)
{
    static unsigned char b[UPACKET + 1];
    (void)arg;
    for (;;) {
        struct net_addr from;
        const int n = net_recvfrom(g_udp, b, sizeof(b), 1000, &from);
        if (n > 0 && n <= UPACKET)
            uplace_deliver(b, n, &from);
        else if (n == -1)
            sleep_ms(20);
    }
    return 0;
}

int net_share_udp(unsigned short port)
{
    const int buf = 256 * 1024;
    pthread_t t;
    const int s = net_udp(port, &g_udp_port);
    if (s < 0)
        return -1;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, &buf, sizeof(buf));
    g_udp = s;
    if (pthread_create(&t, 0, udp_thread, 0)) {
        g_udp = -1;
        close(s);
        return -1;
    }
    pthread_detach(t);
    return 0;
}

static void timeout(int s, int ms)
{
    struct timeval tv;
    if (ms < 0)
        ms = 0;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

static void from_sockaddr(const struct sockaddr_in* a, struct net_addr* out)
{
    memset(out, 0, sizeof(*out));
    memcpy(out->ip, &a->sin_addr, 4);
    out->v4 = 1;
    out->port = ntohs(a->sin_port);
}

int net_init(void)
{
    static int made;
    if (!made++) {
        cond_init_mono(&g_pc);
        cond_init_mono(&g_uc);
    }
    return 0;
}

static int bind_any(int s, unsigned short port, unsigned short* bound)
{
    struct sockaddr_in a;
    socklen_t n = sizeof(a);
    const int one = 1;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(g_bind);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (bind(s, (struct sockaddr*)&a, sizeof(a)) < 0)
        return -1;
    if (bound) {
        if (getsockname(s, (struct sockaddr*)&a, &n) < 0)
            return -1;
        *bound = ntohs(a.sin_port);
    }
    return 0;
}

int net_tcp_listen(unsigned short port, unsigned short* bound)
{
    int s;
    unsigned short got = 0;
    if (g_share && !port)
        return place_open(bound);
    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0)
        return -1;
    if (bind_any(s, port, &got) || listen(s, 4) < 0) {
        close(s);
        return -1;
    }
    if (bound)
        *bound = got;
    if (g_share) {
        g_main = s;
        g_main_port = got;
    }
    return s;
}

int net_accept(int s, struct net_addr* peer, int timeout_ms)
{
    struct sockaddr_in a;
    socklen_t n = sizeof(a);
    int c;
    const int one = 1;
    struct net_addr from;
    if (s >= PLACE)
        return place_accept(s, peer, timeout_ms);
    if (g_share && s == g_main) {
        int left;
        c = later_look(peer, &left);
        if (c >= 0)
            return c;
        if (left && timeout_ms > 50)
            timeout_ms = 50;
    }
    {   /* not SO_RCVTIMEO: BSD stacks (the car's) do not apply it to accept */
        struct pollfd f;
        f.fd = s;
        f.events = POLLIN;
        c = poll(&f, 1, timeout_ms);
        if (c <= 0)
            return c == 0 || errno == EINTR ? -2 : -1;
    }
    c = accept(s, (struct sockaddr*)&a, &n);
    if (c < 0)
        return errno == EAGAIN || errno == EWOULDBLOCK ? -2 : -1;
    setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    from_sockaddr(&a, &from);
    if (g_share && s == g_main && place_take(c, &from))
        return -2;
    if (peer)
        *peer = from;
    return c;
}

int net_recv(int s, void* b, int n, int timeout_ms)
{
    int r;
    timeout(s, timeout_ms);
    r = (int)recv(s, b, (size_t)n, 0);
    if (r < 0)
        return errno == EAGAIN || errno == EWOULDBLOCK ? -2 : -1;
    return r;
}

int net_recv_all(int s, void* b, int n, int timeout_ms)
{
    unsigned char* p = (unsigned char*)b;
    while (n > 0) {
        const int r = net_recv(s, p, n, timeout_ms);
        if (r <= 0)
            return -1;
        p += r;
        n -= r;
    }
    return 0;
}

int net_send(int s, const void* b, int n)
{
    const unsigned char* p = (const unsigned char*)b;
    const int limit = s >= 0 && s < MAX_SOCKETS ? g_send_ms[s] : 0;
    const long long t0 = limit ? ms_now() : 0;
    while (n > 0) {
        const int r = (int)send(s, p, (size_t)n, MSG_NOSIGNAL);
        if (r <= 0)
            return -1;
        p += r;
        n -= r;
        /* only a part went before the timeout: the rest does not get the whole time again */
        if (n > 0 && limit && ms_now() - t0 >= limit)
            return -1;
    }
    return 0;
}

void net_set_send_timeout(int s, int ms)
{
    struct timeval tv;
    if (s >= 0 && s < MAX_SOCKETS)
        g_send_ms[s] = ms;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

int net_udp(unsigned short port, unsigned short* bound)
{
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return -1;
    if (bind_any(s, port, bound)) {
        close(s);
        return -1;
    }
    return s;
}

int net_recvfrom(int s, void* b, int n, int timeout_ms, struct net_addr* from)
{
    struct sockaddr_in a;
    socklen_t k = sizeof(a);
    int r;
    if (s >= UPLACE)
        return uplace_recv(s, b, n, timeout_ms, from);
    timeout(s, timeout_ms);
    r = (int)recvfrom(s, b, (size_t)n, 0, (struct sockaddr*)&a, &k);
    if (r < 0)
        return errno == EAGAIN || errno == EWOULDBLOCK ? -2 : -1;
    if (from)
        from_sockaddr(&a, from);
    return r;
}

int net_sendto(int s, const void* b, int n, const struct net_addr* to)
{
    struct sockaddr_in a;
    if (s >= UPLACE)
        s = g_udp;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(to->port);
    memcpy(&a.sin_addr, to->ip, 4);
    return sendto(s, b, (size_t)n, 0, (struct sockaddr*)&a, sizeof(a)) == n ? 0 : -1;
}

int net_peer(int s, struct net_addr* out)
{
    struct sockaddr_in a;
    socklen_t n = sizeof(a);
    if (getpeername(s, (struct sockaddr*)&a, &n) < 0)
        return -1;
    from_sockaddr(&a, out);
    return 0;
}

void net_close(int s)
{
    if (s < 0)
        return;
    if (s >= UPLACE) {
        uplace_close(s);
        return;
    }
    if (s >= PLACE) {
        place_close(s);
        return;
    }
    shutdown(s, SHUT_RDWR);
    close(s);
}

const char* net_text(const struct net_addr* a, char* buf, unsigned size)
{
    char ip[64];
    inet_ntop(AF_INET, a->ip, ip, sizeof(ip));
    snprintf(buf, size, "%s:%u", ip, a->port);
    return buf;
}
