/* nbt-carplay: the iPhone's data link (iAP2: song, calls, directions) over the Wi-Fi, inside the CarPlay session.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kordoff @ Cars Done
 *
 * Why: while CarPlay has its own sound, the car's Bluetooth sound links to the iPhone are closed (id4_bt.cpp), and the iPhone
 * then ends the link that iAP2 ran over too, 0.05 to 0.5 s later (logs of four cars). It means iAP2 to go on in here: it names
 * iAPChannel in its first SETUP. Accepted, it asks for a stream of type 130 and connects to the port it is given.
 *
 * What comes on that connection: ChaCha20-Poly1305 frames {u16 LE length, ciphertext, tag}, the length as AAD, a counter as the
 * nonce, the key from the seed in the SETUP. In them messages: u32 size of all of it, 12 bytes kind ("sync" wants an answer,
 * "rply" is one), 4 bytes command, 8 bytes number, 4 bytes nothing, then the content: with "comm" the bytes of the link, as they
 * are or in a property list {params: {data}}. Ours go the other way as the command iAPSendMessage on the event connection.
 *
 * It is a link of its own for cp_iap2.c, which begins from the start on it (nbt_carplay_id4.c says when). Nothing of this has
 * run in a car. NBT_CP_IAP_WIFI in the file "settings": 0 = off, 2 = without answers to "sync".
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cp.h"
#include "cp_bplist.h"
#include "cp_clock.h"
#include "cp_crypto.h"

enum { FRAME_MAX = 0x4000, HEAD = 32, MESSAGE_MAX = 80000, WAITING_MAX = 1 << 17, LOOK_MS = 200 };

static struct {
    pthread_mutex_t m;
    pthread_cond_t c;           /* made by the first air_open */
    int made;
    unsigned number, last;      /* number: the link that is open, 0 = none; each has a new one */
    int taken, dropped, ended;  /* cp_iap2.c has it; it wants no more of it; the iPhone closed it */
    int closing;
    int s;
    struct net_addr who;
    unsigned char from_key[32], to_key[32];
    unsigned long long from_n, to_n;
    pthread_t t;
    unsigned char raw[2 * (FRAME_MAX + 18)], plain[MESSAGE_MAX + FRAME_MAX], wait[WAITING_MAX];
    unsigned raw_n, plain_n, wait_n;
} g_air = {.m = PTHREAD_MUTEX_INITIALIZER, .s = -1};

static int setting(void)
{
    const char* e = getenv("NBT_CP_IAP_WIFI");
    return e && *e ? atoi(e) : 1;
}

/* only while CarPlay has the sound: else the car's links stay, and iAP2 with them */
int air_wanted(void)
{
    return g_opt.wireless && g_opt.audio && setting() != 0;
}

/* Is this the beginning of our connection? With one port for all, that decides whose a connection is: 1 yes, 0 no, -1 not
 * enough of it yet */
static int first_frame(const unsigned char key[32], const unsigned char* b, unsigned n)
{
    static unsigned char out[FRAME_MAX];   /* the listening thread only */
    unsigned char nonce[12];
    unsigned k;
    if (n < 2)
        return -1;
    k = get16le(b);
    if (!k || k > FRAME_MAX)
        return 0;
    if (n < k + 18)
        return -1;
    nonce_counter(nonce, 0);
    return !aead_open(key, nonce, b, 2, b + 2, k + 16, out);
}

/* the link's bytes, for air_read; while it is full the iPhone waits */
static void hand_over(const unsigned char* b, unsigned n)
{
    pthread_mutex_lock(&g_air.m);
    while (n && !g_air.closing && !g_air.dropped) {
        const unsigned room = WAITING_MAX - g_air.wait_n, k = n < room ? n : room;
        if (!k) {
            struct timespec t;
            deadline_mono(&t, LOOK_MS);
            pthread_cond_timedwait(&g_air.c, &g_air.m, &t);
            continue;
        }
        memcpy(g_air.wait + g_air.wait_n, b, k);
        g_air.wait_n += k;
        b += k;
        n -= k;
        pthread_cond_broadcast(&g_air.c);
    }
    pthread_mutex_unlock(&g_air.m);
}

static int answer(int c, const unsigned char* message, int with_list)
{
    unsigned char out[2 + HEAD + 64 + 16], in[HEAD + 64], nonce[12];
    unsigned n = HEAD;
    memset(in, 0, sizeof(in));
    if (with_list) {   /* a property list is answered with an empty one */
        struct bp* none = bp_dict();
        unsigned k = 0;
        unsigned char* b = bp_encode(none, &k);
        bp_free(none);
        if (b && k <= 64) {
            memcpy(in + HEAD, b, k);
            n += k;
        }
        free(b);
    }
    put32(in, n);
    memcpy(in + 4, "rply", 4);
    memcpy(in + 20, message + 20, 8);
    put16le(out, n);
    nonce_counter(nonce, g_air.to_n++);
    aead_seal(g_air.to_key, nonce, out, 2, in, n, out + 2);
    return net_send(c, out, (int)(2 + n + 16));
}

/* one whole message; -1 = the connection is of no use any more */
static int message_in(int c, const unsigned char* b, unsigned n)
{
    static int told;
    const unsigned char* data = b + HEAD;
    unsigned len = n - HEAD;
    struct bp* list = 0;
    if (!told++)   /* no content: names and numbers are in it */
        say("iap2 over Wi-Fi: the first message: \"%.4s\" \"%.4s\", %u bytes%s", (const char*)b + 4, (const char*)b + 16, n,
            len >= 8 && !memcmp(data, "bplist00", 8) ? ", a property list" : "");
    if (len >= 8 && !memcmp(data, "bplist00", 8)) {
        const struct bp *p, *d;
        list = bp_decode(data, len);
        p = bp_get(list, "params");
        d = bp_get(p ? p : list, "data");
        data = d && d->type == BP_DATA ? d->d : 0;
        len = data ? d->n : 0;
    }
    if (!memcmp(b + 16, "comm", 4) && len)
        hand_over(data, len);
    bp_free(list);
    if (!memcmp(b + 4, "sync", 4) && setting() != 2)
        return answer(c, b, list != 0);
    return 0;
}

static int frames_in(int c)
{
    unsigned at = 0, used = 0;
    while (g_air.raw_n - at >= 2) {
        const unsigned k = get16le(g_air.raw + at);
        unsigned char nonce[12];
        if (k > FRAME_MAX)
            return -1;
        if (g_air.raw_n - at < k + 18)
            break;
        nonce_counter(nonce, g_air.from_n++);
        if (g_air.plain_n + k > sizeof(g_air.plain) ||
            aead_open(g_air.from_key, nonce, g_air.raw + at, 2, g_air.raw + at + 2, k + 16, g_air.plain + g_air.plain_n)) {
            say("iap2 over Wi-Fi: a frame that is not the iPhone's");
            return -1;
        }
        g_air.plain_n += k;
        at += k + 18;
        used = 0;
        while (g_air.plain_n - used >= HEAD) {
            const unsigned n = get32(g_air.plain + used);
            if (n < HEAD || n > MESSAGE_MAX) {
                say("iap2 over Wi-Fi: a message of %u bytes: not understood", n);
                return -1;
            }
            if (g_air.plain_n - used < n)
                break;
            if (message_in(c, g_air.plain + used, n))
                return -1;
            used += n;
        }
        memmove(g_air.plain, g_air.plain + used, g_air.plain_n - used);
        g_air.plain_n -= used;
    }
    memmove(g_air.raw, g_air.raw + at, g_air.raw_n - at);
    g_air.raw_n -= at;
    return 0;
}

static int over(void)
{
    int r;
    pthread_mutex_lock(&g_air.m);
    r = g_air.closing;
    pthread_mutex_unlock(&g_air.m);
    return r || g_stop;
}

static void* air_thread(void* arg)
{
    struct net_addr peer;
    int c = -2;
    (void)arg;
    while (!over() && (c = net_accept_from(g_air.s, &g_air.who, &peer, LOOK_MS)) == -2)
        ;
    if (c >= 0) {
        say("iap2 over Wi-Fi: the iPhone has connected");
        net_set_send_timeout(c, 5000);
        while (!over()) {
            const int r = net_recv(c, g_air.raw + g_air.raw_n, (int)(sizeof(g_air.raw) - g_air.raw_n), LOOK_MS);
            if (r == -2)
                continue;
            if (r <= 0)
                break;
            cp_heard();
            g_air.raw_n += (unsigned)r;
            if (frames_in(c))
                break;
        }
        net_close(c);
    }
    pthread_mutex_lock(&g_air.m);
    g_air.ended = 1;
    pthread_cond_broadcast(&g_air.c);
    pthread_mutex_unlock(&g_air.m);
    return 0;
}

/* ---- the CarPlay session's side (cp_airplay.c, one at a time: g_use) ---- */

int air_open(const unsigned char from_key[32], const unsigned char to_key[32], const struct net_addr* who, unsigned short* port)
{
    int s;
    air_close();
    if (!g_air.made) {
        cond_init_mono(&g_air.c);
        g_air.made = 1;
    }
    s = net_tcp_listen(0, port);
    if (s < 0) {
        say("iap2 over Wi-Fi: no port");
        return -1;
    }
    net_listen_only(s, who);
    net_listen_kind(s, NET_SEALED, first_frame, from_key);
    g_air.s = s;
    g_air.who = *who;
    memcpy(g_air.from_key, from_key, 32);
    memcpy(g_air.to_key, to_key, 32);
    g_air.from_n = g_air.to_n = 0;
    g_air.raw_n = g_air.plain_n = 0;
    pthread_mutex_lock(&g_air.m);
    g_air.wait_n = 0;
    g_air.taken = g_air.dropped = g_air.ended = g_air.closing = 0;
    pthread_mutex_unlock(&g_air.m);
    if (pthread_create(&g_air.t, 0, air_thread, 0)) {
        net_close(s);
        g_air.s = -1;
        return -1;
    }
    pthread_mutex_lock(&g_air.m);
    if (!++g_air.last)
        ++g_air.last;
    g_air.number = g_air.last;
    pthread_mutex_unlock(&g_air.m);
    return 0;
}

void air_close(void)
{
    int open;
    pthread_mutex_lock(&g_air.m);
    open = g_air.number != 0;
    g_air.number = 0;
    g_air.closing = 1;
    if (open)
        pthread_cond_broadcast(&g_air.c);
    pthread_mutex_unlock(&g_air.m);
    if (!open)
        return;
    net_listen_stop(g_air.s);
    pthread_join(g_air.t, 0);
    net_close(g_air.s);
    g_air.s = -1;
}

/* ---- cp_iap2.c's side ---- */

unsigned air_waiting(void)
{
    unsigned r;
    pthread_mutex_lock(&g_air.m);
    r = g_air.taken || g_air.ended ? 0 : g_air.number;
    pthread_mutex_unlock(&g_air.m);
    return r && airplay_connected() ? r : 0;   /* ours go over the event connection */
}

void air_take(unsigned number)
{
    pthread_mutex_lock(&g_air.m);
    if (g_air.number == number)
        g_air.taken = 1;
    pthread_mutex_unlock(&g_air.m);
}

void air_drop(unsigned number)
{
    pthread_mutex_lock(&g_air.m);
    if (g_air.number == number) {
        g_air.dropped = 1;
        g_air.wait_n = 0;
        pthread_cond_broadcast(&g_air.c);
    }
    pthread_mutex_unlock(&g_air.m);
}

int air_read(unsigned number, unsigned char* b, unsigned n, unsigned ms)
{
    const long long end = ms_now() + ms;
    int r = 0;
    pthread_mutex_lock(&g_air.m);
    for (;;) {
        const long long left = end - ms_now();
        struct timespec t;
        if (g_air.number != number) {
            r = -1;
            break;
        }
        if (g_air.wait_n) {
            const unsigned k = g_air.wait_n < n ? g_air.wait_n : n;
            memcpy(b, g_air.wait, k);
            memmove(g_air.wait, g_air.wait + k, g_air.wait_n - k);
            g_air.wait_n -= k;
            r = (int)k;
            pthread_cond_broadcast(&g_air.c);
            break;
        }
        if (g_air.ended) {
            r = -1;
            break;
        }
        if (left <= 0)
            break;
        deadline_mono(&t, (unsigned)left);
        pthread_cond_timedwait(&g_air.c, &g_air.m, &t);
    }
    pthread_mutex_unlock(&g_air.m);
    return r;
}

int air_write(unsigned number, const unsigned char* b, unsigned n)
{
    int ours;
    pthread_mutex_lock(&g_air.m);
    ours = g_air.number == number && !g_air.ended;
    pthread_mutex_unlock(&g_air.m);
    return ours ? airplay_iap_send(b, n) : -1;
}
