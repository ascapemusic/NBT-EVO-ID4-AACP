/* PC test, 2.3: what the stick receives waits in nbt_wifi's queue while the phone's program is busy; the thread that reads the
 * stick never waits. link.inc is cut out of nbt_wifi.c as it is (tests/test_carplay_host.sh wifi). SPDX-License-Identifier: GPL-3.0-only */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "wifi_link.h"
static pthread_mutex_t g_link_m = PTHREAD_MUTEX_INITIALIZER;
static int g_client = -1, bad;
#include "link.inc"
static void ok(const char* w, int v) { printf("%s %s\n", v ? "ok  " : "FAIL", w); bad += !v; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static int g_s[2];
static void client(int c) { pthread_mutex_lock(&g_link_m); g_client = c; if (c < 0) g_lq_n = 0; pthread_cond_signal(&g_lq_c); pthread_mutex_unlock(&g_link_m); }
static int g_frames, g_other, g_wrong, g_next;
static void drain(int ms)
{
    static unsigned char b[1 << 20]; static unsigned n;
    struct timeval t = {0, ms * 1000};
    ssize_t r;
    setsockopt(g_s[1], SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
    while ((r = recv(g_s[1], b + n, sizeof(b) - n, 0)) > 0) {
        unsigned at = 0;
        n += (unsigned)r;
        for (;;) {   /* a record: as wl_put makes it */
            unsigned char w[3 + WL_MAX], p[1500];
            unsigned len, k;
            if (n - at < 3) break;
            for (len = 0; len <= 1500; ++len) { memset(p, 0, 4); k = wl_put(w, sizeof(w), b[at] == WL_FRAME_TO_STACK || b[at + 2] == WL_FRAME_TO_STACK ? WL_FRAME_TO_STACK : WL_LEASE, p, len); if (!memcmp(w, b + at, 3)) break; }
            if (len > 1500) { ++g_wrong; n = 0; return; }
            if (n - at < 3 + len) break;
            if (len == 1400) { int v; memcpy(&v, b + at + 3, 4); if (v < g_next) ++g_wrong; g_next = v + 1; ++g_frames; } else ++g_other;
            at += 3 + len;
        }
        memmove(b, b + at, n - at); n -= at;
    }
}
int main(void)
{
    pthread_t t;
    unsigned char f[1400], l[10] = {0};
    int i; double a, worst = 0;
    pthread_create(&t, 0, link_writer, 0);
    link_send(WL_FRAME_TO_STACK, f, 1400); ok("nobody there: nothing kept", g_lq_n == 0);
    socketpair(AF_UNIX, SOCK_STREAM, 0, g_s); client(g_s[0]);
    memset(f, 7, sizeof(f));
    for (i = 0; i < 300; ++i) { memcpy(f, &i, 4); a = now(); link_send(WL_FRAME_TO_STACK, f, 1400); a = now() - a; if (a > worst) worst = a; }
    ok("the program busy, 300 frames: never waited for it", worst < 0.02);
    drain(300); ok("all 300 there, in order", g_frames == 300 && !g_wrong && !g_lq_dropped);
    for (; i < 1800; ++i) { memcpy(f, &i, 4); link_send(WL_FRAME_TO_STACK, f, 1400); }
    for (i = 0; i < 20; ++i) link_send(WL_LEASE, l, 10);
    ok("far too much: frames dropped", g_lq_dropped > 0); i = (int)g_lq_dropped;
    drain(300); ok("... none in pieces, the other records all there", !g_wrong && g_other == 20 && g_frames == 1800 - i);
    shutdown(g_s[0], SHUT_RDWR); client(-1); close(g_s[1]);
    socketpair(AF_UNIX, SOCK_STREAM, 0, g_s); client(g_s[0]); g_frames = 0; g_next = 0;
    for (i = 0; i < 5; ++i) { memcpy(f, &i, 4); link_send(WL_FRAME_TO_STACK, f, 1400); }
    drain(300); ok("the next program gets its own from the start", g_frames == 5 && !g_wrong);
    link_send(WL_LEASE, l, 10); link_flush(); ok("the end: what waited is sent", !g_lq_n);
    printf(bad ? "FAILED\n" : "LINK QUEUE TEST OK\n");
    return bad != 0;
}
