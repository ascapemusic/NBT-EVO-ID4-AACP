/* nbt_carplay on iDrive 4: the connection to nbt-aad, which has the car's video decoder, the screen and the controller.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * TCP on 127.0.0.1 (iDrive 4 has no named pipes in RAM), we call, nbt-aad listens; called again every second while it is
 * not there. Messages both ways: {type, 0, 0, 0, u32 BE length, data}, types in cp.h:
 *   C / E  an iPhone's CarPlay session is there / over       K  a key line as nbt_knob's ("R 65536 1", "K 23 1")
 *   P      SPS and PPS, Annex B                              F  send a key frame
 *   V      one picture, Annex B                              S  0 / 1: iDrive / CarPlay has the screen
 *   X      the iPhone gives iDrive the screen                N  Android Auto is running: no CarPlay now
 *   A  1 / 0: the car plays CarPlay's sound / no longer       A  1 off, 2 on, 3 refused, 4 another source was chosen
 *                                                            D  end the session: an Android phone takes over
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "cp.h"

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;   /* g_s and whole messages out */
static int g_s = -1;
static volatile int g_hidden;

static int all_out(int s, const unsigned char* b, unsigned n)
{
    while (n) {
        const int r = (int)send(s, b, n, 0);
        if (r <= 0)
            return -1;
        b += r;
        n -= (unsigned)r;
    }
    return 0;
}

static int all_in(int s, unsigned char* b, unsigned n)
{
    while (n) {
        const int r = (int)recv(s, b, n, 0);
        if (r <= 0)
            return -1;
        b += r;
        n -= (unsigned)r;
    }
    return 0;
}

static int put_message(int s, int type, const void* data, unsigned n)
{
    unsigned char h[8] = {0};
    h[0] = (unsigned char)type;
    put32(h + 4, n);
    return all_out(s, h, 8) || (n && all_out(s, (const unsigned char*)data, n)) ? -1 : 0;
}

int link_send(int type, const void* data, unsigned n)
{
    int r = -1;
    pthread_mutex_lock(&g_m);
    if (g_s >= 0) {
        r = put_message(g_s, type, data, n);
        if (r)
            shutdown(g_s, SHUT_RDWR);   /* the reader below closes it */
    }
    pthread_mutex_unlock(&g_m);
    return r;
}

int link_hidden(void)
{
    return g_hidden;
}

/* The controller's turns: sent once nothing more waits to be read here (what came meanwhile is added up), and while the
 * iPhone is behind, asked again every INPUT_TURNS_MS until the next message comes (cp_input.c) */
static void turns(int s)
{
    struct pollfd f;
    int ms = 0;
    f.fd = s;
    f.events = POLLIN;
    while (!g_stop && poll(&f, 1, ms) == 0 && input_turns())
        ms = INPUT_TURNS_MS;
}

static void* link_thread(void* arg)
{
    int told = 0;
    (void)arg;
    while (!g_stop) {
        struct sockaddr_in a;
        const int one = 1, buf = 256 * 1024;
        struct timeval tv = {3, 0};   /* nbt-aad that takes nothing for 3 s: the connection starts anew */
        int s = socket(AF_INET, SOCK_STREAM, 0);
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_port = htons(g_opt.link_port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (s < 0 || connect(s, (struct sockaddr*)&a, sizeof(a)) < 0) {
            if (!told++)
                say("link: nbt-aad does not listen on 127.0.0.1:%u yet", g_opt.link_port);
            if (s >= 0)
                close(s);
            sleep_ms(1000);
            continue;
        }
        told = 0;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
        setsockopt(s, SOL_SOCKET, SO_SNDBUF, &buf, sizeof(buf));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        say("link: connected to nbt-aad");
        pthread_mutex_lock(&g_m);
        g_s = s;
        if (airplay_connected())   /* it was started again under a running session */
            put_message(s, LINK_UP, 0, 0);
        pthread_mutex_unlock(&g_m);
        audio_link(LINK_SOUND_ANEW);
        for (;;) {
            unsigned char h[8], d[256];
            unsigned n;
            turns(s);
            if (all_in(s, h, 8) || (n = get32(h + 4)) >= sizeof(d) || (n && all_in(s, d, n)))
                break;
            d[n] = 0;
            if (h[0] == LINK_KEY && airplay_connected())
                input_line((const char*)d);
            else if (h[0] == LINK_KEYFRAME && airplay_connected())
                airplay_key_frame();
            else if (h[0] == LINK_SHOWN && n)
                g_hidden = d[0] == 0;
            else if (h[0] == LINK_SOUND && n && d[0] >= LINK_SOUND_OFF && d[0] <= LINK_SOUND_LEFT)
                audio_link(d[0]);
            else if (h[0] == LINK_LEVEL && n == 2)
                audio_level(d[0], d[1]);
            else if (h[0] == LINK_DROP) {
                say("link: an Android phone takes over, the iPhone is off the car's Bluetooth: this session ends");
                airplay_drop();
            } else if (h[0] == LINK_REFUSED)
                say("link: Android Auto is running: the CarPlay picture is not shown");
        }
        pthread_mutex_lock(&g_m);
        g_s = -1;
        pthread_mutex_unlock(&g_m);
        close(s);
        say("link: nbt-aad went away");
    }
    return 0;
}

int link_start(void)
{
    pthread_t t;
    if (pthread_create(&t, 0, link_thread, 0))
        return -1;
    pthread_detach(t);
    return 0;
}
