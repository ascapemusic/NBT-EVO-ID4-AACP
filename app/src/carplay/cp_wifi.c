/* nbt-carplay on iDrive 4, --stick: the lwIP interface on the USB Wi-Fi stick's network, through nbt-wifi
 * (src/wifi/wifi_link.h): Ethernet frames both ways, the access point's data (SSID, passphrase, channel, BSSID, our address
 * 192.168.105.1/24).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 * (license and the section 7 permission for the head unit's libraries: NOTICE.md, "GPLv3 parts")
 *
 * A thread connects to nbt-wifi (again every 0.5 s while it is not there, also after it went: it may come up later than us, or
 * start again), says hello and reads records. The first LINK_UP adds the interface (its MAC address = the BSSID, IPv4
 * 192.168.105.1/24 and an IPv6 link-local address); a LINK_DOWN or a broken connection takes its link down (the session ends:
 * wifi_link_poll()); a later LINK_UP takes it up again.
 * TCP on 127.0.0.1, no local socket; no mDNS (the iPhone gets our address
 * and port over Bluetooth, as over the hotspot), and the program stays for the next session.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "lwip/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/priv/tcp_priv.h"
#include "lwip/tcpip.h"
#include "netif/ethernet.h"
#include "cp.h"
#include "cp_station.h"
#include "cp_clock.h"
#include "cp_wifi.h"
#include "../wifi/wifi_relay.h"

#define GONE_MS 10000   /* an iPhone that is gone closes nothing; one that is there sends something every second */

static struct netif g_netif;
static int g_added;
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_c;
static int g_sock = -1;
static struct wl_up g_up;
static volatile int g_up_now;          /* the access point is up and the interface with it */
static volatile unsigned g_downs;      /* LINK_DOWN / socket lost after an up */
static volatile int g_station;         /* a station is through WPA2 */
static unsigned char g_station_mac[6], g_station_ip[4];
static volatile int g_ip_known;         /* g_station_ip: from its DHCP lease, or from its own packets (cp_station.h) */
static volatile long long g_lease_ms;  /* ms_now() of the latest DHCP ACK */
static volatile long long g_heard_ms;  /* ms_now() of the latest packet from the iPhone's own address (g_station_ip) */
static volatile int g_run;
static unsigned g_port = WIFI_LINK_PORT;
static char g_address[20];
static unsigned long long g_in, g_out, g_out_dropped;

static int send_record(unsigned type, const void* p, unsigned n)
{
    unsigned char b[3 + WL_MAX];
    const unsigned k = wl_put(b, sizeof(b), type, p, n);
    unsigned at = 0;
    int rc = 0;
    pthread_mutex_lock(&g_m);
    if (g_sock < 0 || !k)
        rc = -1;
    while (!rc && at < k) {
        const ssize_t r = send(g_sock, b + at, k - at, 0);
        if (r <= 0)
            rc = -1;
        else
            at += (unsigned)r;
    }
    pthread_mutex_unlock(&g_m);
    return rc;
}

/* lwIP -> nbt-wifi (lwIP's thread) */
static err_t link_output(struct netif* netif, struct pbuf* p)
{
    unsigned char f[1600];
    (void)netif;
    if (p->tot_len > sizeof(f) || !g_up_now) {
        ++g_out_dropped;
        return ERR_OK;
    }
    pbuf_copy_partial(p, f, p->tot_len, 0);
    if (send_record(WL_FRAME_TO_AIR, f, p->tot_len))
        ++g_out_dropped;
    else
        ++g_out;
    return ERR_OK;
}

static err_t netif_setup(struct netif* netif)
{
    netif->name[0] = 'w';
    netif->name[1] = 'i';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, g_up.bssid, 6);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET | NETIF_FLAG_MLD6;
    netif->output = etharp_output;
    netif->output_ip6 = ethip6_output;
    netif->linkoutput = link_output;
    return ERR_OK;
}

/* LINK_UP: the interface added (the first time) or taken up again with this address */
static void bring_up(void)
{
    ip4_addr_t ip, mask, gw;
    IP4_ADDR(&ip, g_up.ip[0], g_up.ip[1], g_up.ip[2], g_up.ip[3]);
    IP4_ADDR(&mask, g_up.netmask[0], g_up.netmask[1], g_up.netmask[2], g_up.netmask[3]);
    IP4_ADDR(&gw, 0, 0, 0, 0);
    LOCK_TCPIP_CORE();
    if (!g_added) {
        if (!netif_add(&g_netif, &ip, &mask, &gw, 0, netif_setup, tcpip_input)) {
            UNLOCK_TCPIP_CORE();
            say("wifi-link: no network interface");
            return;
        }
        g_added = 1;
        netif_set_default(&g_netif);
        netif_create_ip6_linklocal_address(&g_netif, 1);
        netif_ip6_addr_set_state(&g_netif, 0, IP6_ADDR_PREFERRED);
    } else {
        netif_set_down(&g_netif);
        memcpy(g_netif.hwaddr, g_up.bssid, 6);
        netif_set_addr(&g_netif, &ip, &mask, &gw);
    }
    netif_set_up(&g_netif);
    netif_set_link_up(&g_netif);
    UNLOCK_TCPIP_CORE();
    snprintf(g_address, sizeof(g_address), "%u.%u.%u.%u", g_up.ip[0], g_up.ip[1], g_up.ip[2], g_up.ip[3]);
    pthread_mutex_lock(&g_m);
    g_up_now = 1;
    pthread_cond_broadcast(&g_c);
    pthread_mutex_unlock(&g_m);
}

static void take_down(const char* why)
{
    if (!g_up_now)
        return;
    g_up_now = 0;
    g_station = 0;
    g_ip_known = 0;
    g_lease_ms = 0;
    ++g_downs;
    LOCK_TCPIP_CORE();
    if (g_added)
        netif_set_link_down(&g_netif);
    UNLOCK_TCPIP_CORE();
    say("wifi-link: the access point is down (%s)", why);
}

static void frame_in(const unsigned char* f, unsigned n)
{
    struct pbuf* p;
    if (!g_added || !g_up_now || n < 14 || n > 1600)
        return;
    if (g_station && !g_lease_ms) {   /* no DHCP request from it: it goes on with the address it has */
        unsigned char ip[4];
        if (station_sender(f, n, g_station_mac, g_up.ip, g_up.netmask, ip) &&
            (!g_ip_known || memcmp(ip, g_station_ip, 4))) {
            memcpy(g_station_ip, ip, 4);
            g_ip_known = 1;
            say("wifi-link: the iPhone goes on with %u.%u.%u.%u (no DHCP request)", ip[0], ip[1], ip[2], ip[3]);
        }
    }
    /* ARP (sender address) or IPv4 (source address) from the iPhone's address */
    if (g_ip_known && n >= 34 && f[12] == 8 && ((f[13] == 6 && !memcmp(f + 28, g_station_ip, 4)) ||
                                                 (f[13] == 0 && !memcmp(f + 26, g_station_ip, 4))))
        g_heard_ms = ms_now();
    p = pbuf_alloc(PBUF_RAW, (u16_t)n, PBUF_POOL);
    if (!p)
        return;
    pbuf_take(p, f, (u16_t)n);
    if (g_netif.input(p, &g_netif) != ERR_OK)
        pbuf_free(p);
    else
        ++g_in;
}

static void* run(void* arg)
{
    static struct wl_reader r;
    unsigned char b[4096];
    int said = 0;
    (void)arg;
    while (g_run && !g_stop) {
        int s = loop_connect(g_port), hello = 0;
        if (s < 0) {
            if (!said++)
                say("wifi-link: waiting for nbt-wifi (127.0.0.1:%u)", g_port);
            sleep_ms(500);
            continue;
        }
        said = 0;
        pthread_mutex_lock(&g_m);
        g_sock = s;
        pthread_mutex_unlock(&g_m);
        send_record(WL_HELLO, WIFI_LINK_HELLO, (unsigned)strlen(WIFI_LINK_HELLO));
        say("wifi-link: connected to nbt-wifi");
        wl_init(&r);
        for (;;) {
            const ssize_t n = recv(s, b, sizeof(b), 0);
            unsigned at = 0, type, len;
            const unsigned char* p;
            int got = 0;
            if (n <= 0)
                break;
            while (at < (unsigned)n) {
                at += wl_feed(&r, b + at, (unsigned)n - at);
                while ((got = wl_next(&r, &type, &p, &len)) == 1) {
                    if (!hello) {
                        hello = type == WL_HELLO && len == strlen(WIFI_LINK_HELLO) &&
                                !memcmp(p, WIFI_LINK_HELLO, len);
                        if (!hello) {
                            say("wifi-link: not nbt-wifi's hello");
                            got = -1;
                            break;
                        }
                    } else if (type == WL_FRAME_TO_STACK)
                        frame_in(p, len);
                    else if (type == WL_LINK_UP) {
                        struct wl_up up;
                        if (!wl_up_get(p, len, &up)) {
                            pthread_mutex_lock(&g_m);
                            g_up = up;
                            pthread_mutex_unlock(&g_m);
                            say("wifi-link: access point \"%s\" on channel %u, BSSID %02x:%02x:%02x:%02x:%02x:%02x, "
                                "our address %u.%u.%u.%u", up.ssid, up.channel, up.bssid[0], up.bssid[1], up.bssid[2],
                                up.bssid[3], up.bssid[4], up.bssid[5], up.ip[0], up.ip[1], up.ip[2], up.ip[3]);
                            bring_up();
                        }
                    } else if (type == WL_LINK_DOWN)
                        take_down(len && p[0] == WL_DOWN_UNPLUGGED ? "the stick was unplugged"
                                  : len && p[0] == WL_DOWN_ERROR   ? "nbt-wifi reset the stick"
                                                                   : "nbt-wifi stopped it");
                    else if (type == WL_STA_JOINED && len == 6) {
                        memcpy(g_station_mac, p, 6);
                        g_station = 1;
                        say("wifi-link: iPhone ..:%02x:%02x on our Wi-Fi (WPA2 done)", p[4], p[5]);
                    } else if (type == WL_STA_LEFT && len >= 6) {
                        g_station = 0;
                        g_ip_known = 0;
                        g_lease_ms = 0;
                        say("wifi-link: the iPhone left our Wi-Fi (reason %u)", len >= 8 ? (unsigned)p[6] << 8 | p[7]
                                                                                       : 0u);
                    } else if (type == WL_LEASE && len == 10) {
                        memcpy(g_station_ip, p + 6, 4);
                        g_ip_known = 1;
                        g_lease_ms = ms_now();
                        say("wifi-link: DHCP gave the iPhone %u.%u.%u.%u", p[6], p[7], p[8], p[9]);
                    }
                }
                if (got < 0)
                    break;
            }
            if (got < 0)
                break;
        }
        pthread_mutex_lock(&g_m);
        close(s);
        g_sock = -1;
        pthread_mutex_unlock(&g_m);
        take_down("nbt-wifi's socket closed");
        say("wifi-link: %llu frames in, %llu out, %llu dropped", g_in, g_out, g_out_dropped);
        sleep_ms(500);
    }
    return 0;
}

int wifi_link_start(unsigned port)
{
    pthread_t t;
    if (port)
        g_port = port;
    cond_init_mono(&g_c);
    g_run = 1;
    if (pthread_create(&t, 0, run, 0))
        return -1;
    pthread_detach(t);
    return 0;
}

int wifi_link_wait(struct wl_up* up, int timeout_ms)
{
    const long long until = ms_now() + timeout_ms;
    pthread_mutex_lock(&g_m);
    while (!g_up_now && !g_stop && (timeout_ms < 0 || ms_now() < until)) {
        struct timespec t;
        deadline_mono(&t, 500);
        pthread_cond_timedwait(&g_c, &g_m, &t);
    }
    if (g_up_now && up)
        *up = g_up;
    pthread_mutex_unlock(&g_m);
    return g_up_now ? 0 : -1;
}

int wifi_link_is_up(void)
{
    return g_up_now;
}

const char* wifi_link_address(void)
{
    return g_address;
}

long long wifi_link_lease_ms(void)
{
    return g_lease_ms;
}

long long wifi_link_heard_ms(void)
{
    return g_heard_ms;
}

static void ask(const unsigned char* a)   /* who has this address? */
{
    ip4_addr_t ip;
    IP4_ADDR(&ip, a[0], a[1], a[2], a[3]);
    LOCK_TCPIP_CORE();
    if (g_added)
        etharp_request(&g_netif, &ip);
    UNLOCK_TCPIP_CORE();
}

void wifi_link_ask(void)
{
    if (g_station_ip[0] && g_up_now)   /* also after it joined again without a DHCP request: the address it had */
        ask(g_station_ip);
}

/* ---- the iPhone's old session ----
 * On an NBT (2026-12-17) a session ended for a weak Wi-Fi was over for us only. The iPhone went on sending its sound and opened
 * the next one 54 s later, whatever was asked over Bluetooth. So its connections are reset (RST) at our end, and again when the
 * iPhone is heard, as it may have been out of range. A sequence number that is not the one the
 * iPhone expects makes it answer with an ACK (RFC 5961), and lwIP, which does not know the connection any more, resets it with
 * the right one. */
#define OLD_MAX 16
struct old_tcp {
    unsigned char ip[4];
    unsigned short lport, rport;
    u32_t acked, sent, ack;
};

static struct old_tcp g_old[OLD_MAX];   /* wifi_link_poll()'s thread; the end of the program, when that one is over */
static unsigned g_old_n, g_old_times;
static long long g_old_since, g_old_next;

static void reset_tcp(const struct old_tcp* o)   /* under LOCK_TCPIP_CORE */
{
    ip_addr_t us, it;
    IP_ADDR4(&it, o->ip[0], o->ip[1], o->ip[2], o->ip[3]);
    IP_ADDR4(&us, g_up.ip[0], g_up.ip[1], g_up.ip[2], g_up.ip[3]);
    tcp_rst(0, o->acked, o->ack, &us, &it, o->lport, o->rport);
    if (o->sent != o->acked)
        tcp_rst(0, o->sent, o->ack, &us, &it, o->lport, o->rport);
}

void wifi_link_hang_up(void)
{
    struct old_tcp o[OLD_MAX];
    const struct tcp_pcb* p;
    unsigned n = 0, i;
    if (!g_added)
        return;
    LOCK_TCPIP_CORE();
    for (p = tcp_active_pcbs; p && n < OLD_MAX; p = p->next) {
        if (!IP_IS_V4(&p->remote_ip))
            continue;
        memset(&o[n], 0, sizeof(o[n]));
        memcpy(o[n].ip, &ip_2_ip4(&p->remote_ip)->addr, 4);
        o[n].lport = p->local_port;
        o[n].rport = p->remote_port;
        o[n].acked = p->lastack;
        o[n].sent = p->snd_nxt;
        o[n].ack = p->rcv_nxt;
        ++n;
    }
    for (i = 0; i < n && g_up_now; ++i)
        reset_tcp(&o[i]);
    for (i = 0; i < n; ++i) {   /* gone here too: else an orderly end (FIN) is sent again and again, and reaches the iPhone first */
        struct tcp_pcb* q;
        for (q = tcp_active_pcbs; q && !(q->local_port == o[i].lport && q->remote_port == o[i].rport && IP_IS_V4(&q->remote_ip) &&
                                         !memcmp(&ip_2_ip4(&q->remote_ip)->addr, o[i].ip, 4)); q = q->next) {
        }
        if (q)
            tcp_abort(q);
    }
    UNLOCK_TCPIP_CORE();
    if (n) {
        memcpy(g_old, o, sizeof(o[0]) * n);
        g_old_n = n;
        g_old_times = 0;
        g_old_since = ms_now();
        say("wifi-link: %u connection(s) of the iPhone reset", n);
        sleep_ms(100);   /* on their way to nbt-wifi */
    }
}

static void hang_up_old(void)
{
    const long long now = ms_now();
    unsigned i;
    if (!g_old_n || now < g_old_next || !g_up_now)
        return;
    g_old_next = now + 1000;
    if (g_heard_ms < g_old_since) {
        ask(g_old[0].ip);   /* back on the Wi-Fi without a DHCP request its address is not known yet */
        return;
    }
    LOCK_TCPIP_CORE();
    for (i = 0; i < g_old_n; ++i)
        reset_tcp(&g_old[i]);
    UNLOCK_TCPIP_CORE();
    if (!g_old_times)
        say("wifi-link: the iPhone is heard: %u connection(s) of the session before reset", g_old_n);
    if (++g_old_times >= 3)
        g_old_n = 0;
}

void wifi_link_poll(int connected)
{
    static long long since;
    static unsigned downs;
    const long long now = ms_now();
    const char* why = 0;
    if (!connected) {
        since = 0;
        hang_up_old();
        return;
    }
    if (!since) {
        since = now;
        downs = g_downs;
        g_old_n = 0;   /* this session's connections must not be taken for the old ones */
    }
    if (!g_up_now || g_downs != downs)
        why = "the stick's network went down";
    else if (now - since > GONE_MS && now - g_heard_ms > GONE_MS)
        why = "nothing heard from the iPhone for 10 s (out of range?)";
    else if (now - g_heard_ms > GONE_MS / 2)
        wifi_link_ask();   /* it answers, when it is there */
    if (!why)
        return;
    say("wifi-link: %s: session over", why);
    wifi_link_hang_up();
    airplay_drop();
    since = 0;
}
