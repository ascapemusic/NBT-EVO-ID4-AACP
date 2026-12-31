/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 * Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
 *
 * Host test: music, a long digital silence that the iPhone goes on sending, music again. The output is closed in the silence; what
 * came meanwhile must not be played before the music, or all that follows is seconds late. Both by cable (WL 0) and wirelessly (1).
 * cp_audio.c with an output that takes sound at real speed. */
#include <stdarg.h>
#include "cp_audio.c"

struct cp_options g_opt;
volatile int g_stop;
long long ms_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return 100000 + t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}
void sleep_ms(unsigned m) { usleep(m * 1000); }
void say(const char* f, ...) { (void)f; }
void cp_heard(void) {}
unsigned get16(const unsigned char* p) { return p[0] << 8 | p[1]; }
unsigned get32(const unsigned char* p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
void put16le(unsigned char* p, unsigned v) { (void)p; (void)v; }
void put32le(unsigned char* p, unsigned v) { (void)p; (void)v; }
int file_read(const char* p, void* b, unsigned n) { (void)p; (void)b; (void)n; return -1; }
void flag_set(const char* p, const char* t) { (void)p; (void)t; }
void flag_clear(const char* p) { (void)p; }
int net_recvfrom(int s, void* b, int n, int t, struct net_addr* f) { (void)s; (void)b; (void)n; (void)t; (void)f; return -2; }
int net_sendto(int s, const void* b, int n, const struct net_addr* t) { (void)s; (void)b; (void)n; (void)t; return 0; }
void net_udp_claim(int s, const struct net_addr* f) { (void)s; (void)f; }
int net_udp_in(int c, unsigned short* b) { (void)c; (void)b; return -1; }
void net_close(int s) { (void)s; }
int aead_open(const unsigned char* k, const unsigned char* n, const unsigned char* a, unsigned an, const unsigned char* in, unsigned inn,
              unsigned char* o) { (void)k; (void)n; (void)a; (void)an; (void)in; (void)inn; (void)o; return -1; }
const char* codec_name(int c) { (void)c; return "LPCM"; }
int audio_format(unsigned long long f, int* c, int* r, int* h) { (void)f; (void)c; (void)r; (void)h; return -1; }
struct decoder* decoder_open(int c, int r, int h) { (void)c; (void)r; (void)h; return 0; }
int decoder_rate(const struct decoder* d) { (void)d; return 0; }
int decoder_channels(const struct decoder* d) { (void)d; return 0; }
int decoder_run(struct decoder* d, const unsigned char* i, unsigned n, short* o, unsigned m) { (void)d; (void)i; (void)n; (void)o; (void)m; return -1; }
void decoder_close(struct decoder* d) { (void)d; }
struct bp* bp_add(struct bp* a, struct bp* b) { (void)a; (void)b; return 0; }
struct bp* bp_dict(void) { return 0; }
struct bp* bp_set(struct bp* a, const char* k, struct bp* b) { (void)a; (void)k; (void)b; return 0; }
struct bp* bp_int(long long v) { (void)v; return 0; }
struct bp* bp_uint(unsigned long long v) { (void)v; return 0; }
int airplay_connected(void) { return 1; }
int airplay_in_speech(void) { return 0; }
void airplay_drop(void) {}
void input_media_pause(void) {}

static volatile long long g_on_at;   /* the car says yes 300 ms after it was asked */
int link_send(int t, const void* d, unsigned n)
{
    (void)t;
    if (n && ((const char*)d)[0])
        g_on_at = ms_now() + 300;
    return 0;
}

static short g_out[2][2048];
static int g_which;
static volatile long long g_heard;
static long long g_next;
static int out_o(void** h, const struct a2i_config* c) { (void)c; *h = &g_which; g_next = 0; return 0; }
static int out_c(void** h) { *h = 0; return 0; }
static int out_n(void* h) { (void)h; return ms_now() >= g_next ? 0 : 1; }
static int out_b(void* h, void** b, size_t* n) { (void)h; *b = g_out[g_which ^= 1]; *n = 4096; return 0; }
static int out_w(void* h, const void* b, size_t n, uint32_t f)
{
    const short* p = b;
    unsigned i;
    (void)h; (void)f;
    for (i = 0; i < n / 2; ++i)
        if (p[i] > 500 && !g_heard)
            g_heard = ms_now();
    g_next = ms_now() + 20;
    return 0;
}

static struct stream g_in;
static void feed(int value, int ms)
{
    static short dec[5760 * 2];
    static unsigned ts, seq;
    unsigned char pcm[480 * 4];
    const long long at = ms_now();
    unsigned i;
    int k;
    for (k = 0; k < ms / 10; ++k) {
        for (i = 0; i < 960; ++i) {
            pcm[2 * i] = (unsigned char)(value >> 8);
            pcm[2 * i + 1] = (unsigned char)value;
        }
        process_audio_packet(&g_in, dec, pcm, sizeof(pcm), ts, seq & 0xffff, 0, 96);
        ts += 480;
        ++seq;
        if (g_on_at && ms_now() >= g_on_at) {
            g_on_at = 0;
            audio_link(LINK_SOUND_ON);
        }
        while (ms_now() < at + 10 * (k + 1))
            usleep(500);
    }
}

int main(void)
{
    pthread_t t;
    long long a, first, again;
    unsigned behind;
    int bad;
    g_opt.link_port = 1;
    g_opt.wireless = WL;
    g_opt.audio = 1;
    q_init(&g_q[Q_MEDIA], "media", RATE * (WL ? 4 : 2), WL ? RATE / 4 : RATE / 10);
    q_init(&g_q[Q_PROMPT], "prompts", RATE * 3, RATE / 20);
    q_init(&g_q[Q_VOICE], "voice", RATE * 3, RATE / 20);
    g_a2i.open = out_o;
    g_a2i.close = out_c;
    g_a2i.notification = out_n;
    g_a2i.buffer = out_b;
    g_a2i.write = out_w;
    g_in.type = 100 + 2 * WL;
    g_in.queue = Q_MEDIA;
    g_in.codec = CODEC_LPCM;
    g_in.rate = RATE;
    g_in.channels = 2;
    snprintf(g_in.audio_type, sizeof(g_in.audio_type), "media");
    g_in.on = 1;
    pthread_create(&t, 0, main_thread, 0);
    a = ms_now();
    feed(3000, 2000);
    first = g_heard ? g_heard - a : -1;
    feed(0, 9000);
    printf("the output in the silence: %s\n", g_main.h ? "open" : "closed");
    bad = g_main.h != 0;
    g_heard = 0;
    a = ms_now();
    feed(3000, 2500);
    again = g_heard ? g_heard - a : -1;
    behind = g_q[Q_MEDIA].count / (RATE / 1000);
    printf("%s: music heard %lld ms after it came, after the silence %lld ms, then %u ms behind\n", WL ? "wireless" : "by cable", first, again, behind);
    bad |= first < 0 || first > 900 || again < 0 || again > 900 || behind > 500;
    puts(bad ? "FAIL" : "OK");
    return bad;
}
