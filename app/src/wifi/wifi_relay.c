/* nbt-wifi on iDrive 4: Android Auto's TCP connection between the phone (lwIP on the stick's network) and nbt-aad
 * (wifi_relay.h).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * nbt-aad decides who may have a session, as over the hotspot: it closes the connection of a phone it does not want, and we
 * close the phone's then. A phone that is gone without a word is found by lwIP's keep-alive here (nbt-aad's own only sees us):
 * 10 s of silence, then 3 questions 3 s apart.
 */
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#define iovec iovec   /* QNX has it from pthread.h: not once more in lwip/sockets.h */
#include "lwip/etharp.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/sockets.h"
#include "lwip/priv/tcp_priv.h"
#include "lwip/tcpip.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"
#include "wifi_relay.h"

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));   /* nbt_wifi.c */

#define SESSIONS 4   /* at a time: one that ends, one that comes, and some that nbt-aad refuses */

struct session {
    int phone, car;
    volatile int over;
    pthread_t from_car;
    unsigned long long in, out;
};

static struct netif g_netif;
static int g_added;
static volatile int g_up;   /* written with g_up_m, so that relay_frame() on another processor core sees the interface whole */
static pthread_mutex_t g_up_m = PTHREAD_MUTEX_INITIALIZER;   /* never held while anything else is waited for */
static unsigned char g_mac[6];
static unsigned g_port, g_car_port;
static void (*g_send)(const unsigned char* f, unsigned n);
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static struct session* g_s[SESSIONS];
static unsigned g_dropped;

static err_t link_output(struct netif* netif, struct pbuf* p)
{
    unsigned char f[1600];
    (void)netif;
    if (p->tot_len <= sizeof(f) && g_up) {
        pbuf_copy_partial(p, f, p->tot_len, 0);
        g_send(f, p->tot_len);
    }
    return ERR_OK;   /* lost on the air or here is the same to TCP */
}

static err_t netif_setup(struct netif* netif)
{
    netif->name[0] = 'a';
    netif->name[1] = 'a';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, g_mac, 6);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    netif->output = etharp_output;
    netif->linkoutput = link_output;
    return ERR_OK;
}

static void up_set(int up)
{
    pthread_mutex_lock(&g_up_m);
    g_up = up;
    pthread_mutex_unlock(&g_up_m);
}

static void session_over(struct session* s)
{
    pthread_mutex_lock(&g_m);
    if (!s->over) {
        s->over = 1;
        lwip_shutdown(s->phone, SHUT_RDWR);
        car_end(s->car);
    }
    pthread_mutex_unlock(&g_m);
}

/* nbt-aad -> the phone */
static void* from_car(void* arg)
{
    struct session* s = (struct session*)arg;
    unsigned char* b = (unsigned char*)malloc(16384);
    while (b && !s->over) {
        int n = car_read(s->car, b, 16384), at = 0;
        if (n == -2)
            continue;
        if (n <= 0)
            break;
        s->out += (unsigned)n;
        while (at < n) {
            const int r = lwip_send(s->phone, b + at, (size_t)(n - at), 0);
            if (r <= 0)
                break;
            at += r;
        }
        if (at < n)
            break;
    }
    free(b);
    session_over(s);
    return 0;
}

/* the phone -> nbt-aad; this thread ends the session */
static void* session_run(void* arg)
{
    struct session* s = (struct session*)arg;
    unsigned char* b = (unsigned char*)malloc(32768);
    const char* why = "nbt-aad closed it";
    unsigned i;
    int started = b && !pthread_create(&s->from_car, 0, from_car, s);
    while (started && !s->over) {
        const int n = lwip_recv(s->phone, b, 32768, 0);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
            continue;
        if (n <= 0) {
            if (!s->over)
                why = n ? "the phone is gone" : "the phone closed it";
            break;
        }
        s->in += (unsigned)n;
        if (car_write(s->car, b, (unsigned)n))
            break;
    }
    session_over(s);
    if (started)
        pthread_join(s->from_car, 0);
    pthread_mutex_lock(&g_m);
    for (i = 0; i < SESSIONS; ++i)
        if (g_s[i] == s)
            g_s[i] = 0;
    pthread_mutex_unlock(&g_m);
    lwip_close(s->phone);
    car_close(s->car);
    say("relay: Android Auto connection over (%s): %llu KB from the phone, %llu KB to it", g_up ? why : "no network any more",
        s->in / 1024, s->out / 1024);
    free(b);
    free(s);
    return 0;
}

static void phone_socket(int s)
{
    const int one = 1, idle = 10, every = 3, times = 3;
    struct timeval t;
    lwip_setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    lwip_setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
    lwip_setsockopt(s, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
    lwip_setsockopt(s, IPPROTO_TCP, TCP_KEEPINTVL, &every, sizeof(every));
    lwip_setsockopt(s, IPPROTO_TCP, TCP_KEEPCNT, &times, sizeof(times));
    t.tv_sec = 0;
    t.tv_usec = 500000;
    lwip_setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
    t.tv_sec = 15;
    t.tv_usec = 0;
    lwip_setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof(t));
}

static void* accept_run(void* arg)
{
    const int ls = (int)(size_t)arg;
    for (;;) {
        struct sockaddr_in a;
        socklen_t n = sizeof(a);
        unsigned char ip[4];
        struct session* s;
        pthread_t t;
        unsigned i;
        const int c = lwip_accept(ls, (struct sockaddr*)&a, &n);
        if (c < 0) {
            sys_msleep(200);
            continue;
        }
        memcpy(ip, &a.sin_addr, 4);
        phone_socket(c);
        s = (struct session*)calloc(1, sizeof(*s));
        if (s) {
            s->phone = c;
            s->car = car_connect(g_car_port);
        }
        if (!s || s->car < 0) {
            say("relay: a phone (%u.%u.%u.%u) calls for Android Auto, nbt-aad does not listen on 127.0.0.1:%u", ip[0], ip[1], ip[2],
                ip[3], g_car_port);
            free(s);
            lwip_close(c);
            continue;
        }
        pthread_mutex_lock(&g_m);
        for (i = 0; i < SESSIONS && g_s[i]; ++i) {
        }
        if (i < SESSIONS)
            g_s[i] = s;
        pthread_mutex_unlock(&g_m);
        if (i == SESSIONS || pthread_create(&t, 0, session_run, s)) {
            if (i < SESSIONS) {
                pthread_mutex_lock(&g_m);
                g_s[i] = 0;
                pthread_mutex_unlock(&g_m);
            }
            say("relay: too many connections: one refused");
            car_close(s->car);
            lwip_close(c);
            free(s);
            continue;
        }
        pthread_detach(t);
        say("relay: Android Auto connection from %u.%u.%u.%u:%u, handed to nbt-aad", ip[0], ip[1], ip[2], ip[3],
            (unsigned)lwip_ntohs(a.sin_port));
    }
    return 0;
}

/* as cp_net_lwip.c, resend_soon: a lost segment goes out again after 2 s at most, not after ever longer times */
static void resend_soon(void* arg)
{
    struct tcp_pcb* p;
    for (p = tcp_active_pcbs; p; p = p->next)
        if (p->state != SYN_SENT && p->rto > 2000 / TCP_SLOW_INTERVAL)
            p->rto = 2000 / TCP_SLOW_INTERVAL;
    sys_timeout(200, resend_soon, arg);
}

static void ready(void* arg)
{
    resend_soon(0);
    sys_sem_signal((sys_sem_t*)arg);
}

int relay_start(unsigned port, unsigned car_port, void (*send)(const unsigned char* f, unsigned n))
{
    struct sockaddr_in a;
    const int one = 1;
    pthread_t t;
    sys_sem_t up;
    int s;
    g_port = port;
    g_car_port = car_port;
    g_send = send;
    if (sys_sem_new(&up, 0) != ERR_OK)
        return -1;
    tcpip_init(ready, &up);
    sys_arch_sem_wait(&up, 0);
    sys_sem_free(&up);
    s = lwip_socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof(a));
    a.sin_len = sizeof(a);
    a.sin_family = AF_INET;
    a.sin_port = lwip_htons((u16_t)port);
    if (s < 0)
        return -1;
    lwip_setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (lwip_bind(s, (struct sockaddr*)&a, sizeof(a)) < 0 || lwip_listen(s, 4) < 0 ||
        pthread_create(&t, 0, accept_run, (void*)(size_t)s)) {
        lwip_close(s);
        return -1;
    }
    pthread_detach(t);
    return 0;
}

void relay_up(const unsigned char mac[6], const unsigned char ip[4], const unsigned char mask[4])
{
    ip4_addr_t i, m, gw;
    IP4_ADDR(&i, ip[0], ip[1], ip[2], ip[3]);
    IP4_ADDR(&m, mask[0], mask[1], mask[2], mask[3]);
    IP4_ADDR(&gw, 0, 0, 0, 0);
    LOCK_TCPIP_CORE();
    memcpy(g_mac, mac, 6);
    if (!g_added) {
        if (!netif_add(&g_netif, &i, &m, &gw, 0, netif_setup, tcpip_input)) {
            UNLOCK_TCPIP_CORE();
            say("relay: no network interface: no Android Auto over this stick");
            return;
        }
        g_added = 1;
        netif_set_default(&g_netif);
    } else {
        memcpy(g_netif.hwaddr, mac, 6);
        netif_set_addr(&g_netif, &i, &m, &gw);
    }
    netif_set_up(&g_netif);
    netif_set_link_up(&g_netif);
    UNLOCK_TCPIP_CORE();
    up_set(1);
    say("relay: Android Auto may come to %u.%u.%u.%u:%u", ip[0], ip[1], ip[2], ip[3], g_port);
}

void relay_down(void)
{
    unsigned i;
    if (!g_up)
        return;
    up_set(0);
    LOCK_TCPIP_CORE();
    netif_set_link_down(&g_netif);
    netif_set_down(&g_netif);
    UNLOCK_TCPIP_CORE();
    pthread_mutex_lock(&g_m);
    for (i = 0; i < SESSIONS; ++i)
        if (g_s[i] && !g_s[i]->over) {
            g_s[i]->over = 1;
            car_end(g_s[i]->car);
            lwip_shutdown(g_s[i]->phone, SHUT_RDWR);
        }
    pthread_mutex_unlock(&g_m);
}

void relay_frame(const unsigned char* f, unsigned n)
{
    struct pbuf* p;
    int up;
    pthread_mutex_lock(&g_up_m);
    up = g_up;
    pthread_mutex_unlock(&g_up_m);
    if (!up || n < 14 || n > 1600)
        return;
    p = pbuf_alloc(PBUF_RAW, (u16_t)n, PBUF_POOL);
    if (!p)
        return;
    pbuf_take(p, f, (u16_t)n);
    if (g_netif.input(p, &g_netif) != ERR_OK) {
        pbuf_free(p);
        ++g_dropped;
        if (g_dropped == 1 || g_dropped % 1000 == 0)
            say("relay: %u frame(s) dropped: lwIP's queue is full", g_dropped);
    }
}
