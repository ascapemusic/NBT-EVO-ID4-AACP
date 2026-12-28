/* nbt_carplay host test: the NCM link (NTB16) and lwIP. Two processes, each with its own lwIP, joined by two pipes that carries NTB16 blocks in random pieces (as USB transfers may cut them): the "car" (as nbt_carplay) and
 * the "phone", which finds the car by its link-local address (neighbour discovery), sends 2 MB over TCP and gets them
 * back, and a UDP datagram. The "USB" refuses about one full 512-byte packet in five, as the iPhone 18 Pro does (cp_usb.c):
 * where its line levels have seven high ones, 01 and one of some patterns around them. The same packet again is refused
 * again, and two such spots close together can need opposite levels: link_output() has to repack and cut the frames.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <pthread.h>
#include "lwip/sockets.h"
#include "cp.h"

struct cp_options g_opt;
volatile int g_stop;
void cp_reached(int step) { (void)step; }
void airplay_drop(void) {}   /* wifi_link_poll() (cp_wifi.c), not used here */

static int g_fd, g_rd;
static unsigned g_blocks, g_refused;

/* a USB packet (DATA0, its bytes, CRC16) as levels on the line; 1 = it has a spot the iPhone does not take */
static int hard(const unsigned char* b, unsigned n)
{
    static unsigned char lv[(520 * 8) * 7 / 6 + 16];
    unsigned m = 0, i, k, crc = 0xffff;
    int level = 0, ones = 1;
    for (i = 0; i < n + 3; ++i) {
        const unsigned x = !i ? 0xc3 : i <= n ? b[i - 1] : i == n + 1 ? ~crc & 255 : ~crc >> 8 & 255;
        if (i && i <= n)
            for (crc ^= x, k = 0; k < 8; ++k)
                crc = crc & 1 ? crc >> 1 ^ 0xa001 : crc >> 1;
        for (k = 0; k < 8; ++k) {
            if (x >> k & 1)
                ++ones;
            else
                level ^= 1, ones = 0;
            lv[m++] = (unsigned char)level;
            if (ones == 6)
                lv[m++] = (unsigned char)(level ^= 1), ones = 0;
        }
    }
    for (i = 10; i + 14 < m; ++i) {
        unsigned x = 0;
        for (k = 0; k < 7 && lv[i + k]; ++k)
            ;
        if (k < 7 || lv[i + 7] || !lv[i + 8])
            continue;
        for (k = 1; k <= 8; ++k)
            x = x * 2 + lv[i - k];
        for (k = 9; k < 13; ++k)
            x = x * 2 + lv[i + k];
        if (x * 2654435761u >> 27 == 5)
            return 1;
    }
    return 0;
}

static unsigned g_row, g_row_max;

static int send_block(void* ctx, const unsigned char* b, unsigned n)
{
    unsigned i, k;
    (void)ctx;
    for (i = 0; i < n; i += 512)
        if (hard(b + i, n - i < 512 ? n - i : 512)) {
            ++g_refused;
            if (++g_row > g_row_max)
                g_row_max = g_row;
            usleep(100);
            return 1;
        }
    g_row = 0;
    ++g_blocks;
    while (n) {   /* in random pieces */
        k = 1 + (unsigned)rand() % n;
        if (write(g_fd, b, k) != (ssize_t)k)
            return -1;
        b += k;
        n -= k;
    }
    return 0;
}

static void* rx(void* a)
{
    unsigned char b[3000];
    (void)a;
    for (;;) {
        const ssize_t n = read(g_rd, b, 1 + (unsigned)rand() % sizeof(b));
        if (n <= 0)
            return 0;
        ncm_input(b, (unsigned)n);
    }
}

static void up(const unsigned char mac[6])
{
    pthread_t t;
    net_use_cable();
    net_init();
    ncm_start(mac, 512, send_block, 0);
    pthread_create(&t, 0, rx, 0);
}

static const unsigned char CAR[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55}, PHONE[6] = {0x02, 0xaa, 0xbb, 0xcc, 0xdd, 0xee};

static int car(void)
{
    unsigned short port;
    int l, c, u, total = 0;
    unsigned char b[8192];
    struct net_addr from;
    up(CAR);
    l = net_tcp_listen(7000, &port);
    u = net_udp(7001, 0);
    c = net_accept(l, 0, 20000);
    if (c < 0)
        return say("car: no connection"), 1;
    for (;;) {
        const int n = net_recv(c, b, sizeof(b), 10000);
        if (n <= 0)
            break;
        net_send(c, b, n);
        total += n;
    }
    say("car: echoed %d bytes; %u blocks sent, %u refused, at most %u in a row", total, g_blocks, g_refused, g_row_max);
    if (g_refused < 100 || g_row_max > 60)
        return say("car: %s", g_refused < 100 ? "hardly a block was refused" : "a frame needed too many ways"), 1;
    {
        int n;
        while ((n = net_recvfrom(u, b, sizeof(b), 2000, &from)) > 0)
            net_sendto(u, b, n, &from);
    }
    return 0;
}

static int phone(void)
{
    struct sockaddr_in6 a;
    int s, sent = 0, got = 0, i;
    static unsigned char out[2 << 20], in[2 << 20];
    up(PHONE);
    memset(&a, 0, sizeof(a));
    a.sin6_len = sizeof(a);
    a.sin6_family = AF_INET6;
    a.sin6_port = lwip_htons(7000);
    /* fe80::0011:22ff:fe33:4455 from the car's MAC (EUI-64, universal/local bit flipped) */
    {
        unsigned char ip[16] = {0xfe, 0x80, 0, 0, 0, 0, 0, 0, 0x02 ^ 0x02, 0x11, 0x22, 0xff, 0xfe, 0x33, 0x44, 0x55};
        memcpy(&a.sin6_addr, ip, 16);
    }
    sleep(1);
    s = lwip_socket(AF_INET6, SOCK_STREAM, 0);
    if (lwip_connect(s, (struct sockaddr*)&a, sizeof(a)) < 0)
        return say("phone: connect failed"), 1;
    say("phone: connected to the car");
    for (i = 0; i < (int)sizeof(out); ++i)
        out[i] = (unsigned char)rand();
    while (sent < (int)sizeof(out) || got < (int)sizeof(out)) {
        if (sent < (int)sizeof(out)) {
            const int k = (int)sizeof(out) - sent < 30000 ? (int)sizeof(out) - sent : 30000;
            const int n = lwip_send(s, out + sent, (size_t)k, MSG_DONTWAIT);
            if (n > 0)
                sent += n;
        }
        {
            const int n = lwip_recv(s, in + got, sizeof(in) - (size_t)got, MSG_DONTWAIT);
            if (n > 0)
                got += n;
            else
                usleep(1000);
        }
    }
    lwip_close(s);
    if (memcmp(in, out, sizeof(out)))
        return say("phone: echo differs"), 1;
    say("phone: 2 MB echoed over TCP, identical");
    {
        int u = lwip_socket(AF_INET6, SOCK_DGRAM, 0);
        char b[64];
        struct timeval tv = {1, 0};
        int k, ok = 0;
        a.sin6_port = lwip_htons(7001);
        lwip_setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        for (k = 0; k < 5 && !ok; ++k) {   /* a datagram cannot be cut and may be lost: another one */
            char d[16];
            snprintf(d, sizeof(d), "datagr%02d", k * 7);
            lwip_sendto(u, d, 8, 0, (struct sockaddr*)&a, sizeof(a));
            ok = lwip_recv(u, b, sizeof(b), 0) == 8 && !memcmp(b, d, 8);
        }
        if (!ok)
            return say("phone: no UDP echo"), 1;
        say("phone: UDP echoed");
    }
    return 0;
}

int main(void)
{
    int ab[2], ba[2], st = 1;
    pid_t pid;
    setvbuf(stdout, 0, _IOLBF, 0);
    cp_random_init();
    if (pipe(ab) || pipe(ba))   /* car -> phone, phone -> car */
        return 1;
    pid = fork();
    if (!pid) {
        g_fd = ba[1];
        g_rd = ab[0];
        _exit(phone());
    }
    g_fd = ab[1];
    g_rd = ba[0];
    alarm(60);
    {
        const int c = car();
        waitpid(pid, &st, 0);
        printf("%s\n", !c && WIFEXITED(st) && !WEXITSTATUS(st) ? "NCM TEST OK" : "NCM TEST FAILED");
        return !(!c && WIFEXITED(st) && !WEXITSTATUS(st));
    }
}
