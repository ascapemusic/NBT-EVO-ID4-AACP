/* nbt_carplay host test: the microphone for calls (cp_mic.c) with a pretend sound router: the car's own processed microphone
 * when asked for, and the usual one when that cannot be opened, brings nothing or is silent.
 * SPDX-License-Identifier: GPL-3.0-only */
#include "cp_mic.c"
#include <unistd.h>
struct cp_options g_opt;
volatile int g_stop;
static int g_bad, g_mode, g_packets;   /* car's microphone: 0 works, 1 not to be opened, 2 nothing comes, 3 silent */
static long long g_clk = 1000;
static char g_endpoint[64];
static unsigned g_ch, g_opens;
static short g_buf[1024];
static pthread_mutex_t g_tm = PTHREAD_MUTEX_INITIALIZER;
long long ms_now(void) { long long r; pthread_mutex_lock(&g_tm); r = g_clk; pthread_mutex_unlock(&g_tm); return r; }
static void on(int ms) { pthread_mutex_lock(&g_tm); g_clk += ms; pthread_mutex_unlock(&g_tm); usleep(50); }
void sleep_ms(unsigned ms) { on((int)ms); }
void say(const char* f, ...) { (void)f; }
void flag_set(const char* p, const char* t) { (void)p; (void)t; }
void flag_clear(const char* p) { (void)p; }
void put16(unsigned char* p, unsigned v) { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }
void put32(unsigned char* p, unsigned v) { put16(p, v >> 16); put16(p + 2, v & 0xffff); }
void nonce_counter(unsigned char n[12], unsigned long long c) { (void)c; memset(n, 0, 12); }
void put64le(unsigned char* p, unsigned long long v) { (void)p; (void)v; }
int aead_seal(const unsigned char k[32], const unsigned char n[12], const unsigned char* a, unsigned an, const unsigned char* i, unsigned in, unsigned char* o)
{ (void)k; (void)n; (void)a; (void)an; (void)i; (void)in; (void)o; return 0; }
int net_udp(unsigned short p, unsigned short* b) { (void)p; (void)b; return 7; }
int net_sendto(int s, const void* b, int n, const struct net_addr* t) { (void)s; (void)b; (void)t; ++g_packets; return n; }
void net_close(int s) { (void)s; }
int audio_far_level(void) { return 0; }
const char* codec_name(int c) { (void)c; return "x"; }
struct encoder* encoder_open(int r, int c) { (void)r; (void)c; return 0; }
int encoder_run(struct encoder* e, const short* i, unsigned f, unsigned char* o, unsigned s) { (void)e; (void)i; (void)f; (void)o; (void)s; return -1; }
void encoder_close(struct encoder* e) { (void)e; }
static int car(void) { return !strcmp(g_endpoint, "/output_mono_MIC_Prepro"); }
static int o(void** h, const struct a2i_config* c)
{
    snprintf(g_endpoint, sizeof(g_endpoint), "%s", c->endpoint);
    g_ch = c->channels;
    ++g_opens;
    *h = 0;
    if (car() && g_mode == 1)
        return -5;
    *h = g_buf;
    return 0;
}
static int cl(void** h) { *h = 0; return 0; }
static int st(void* h) { (void)h; return 0; }
static int no(void* h) { (void)h; if (car() && g_mode == 2) return 1; on(16); return 0; }
static int bu(void* h, void** b, size_t* n)
{
    unsigned i;
    (void)h;
    for (i = 0; i < 1024; ++i)
        g_buf[i] = car() && g_mode == 3 ? 0 : (short)(i % 2 ? 100 : -100);
    *b = g_buf;
    *n = 512;
    return 0;
}
int a2i_load(struct a2i* a) { memset(a, 0, sizeof(*a)); a->open = o; a->close = cl; a->start = st; a->stop = st; a->notification = no; a->buffer = bu; return 0; }
static void run(int mode, int call, int ms)
{
    const long long end = ms_now() + ms;
    pthread_t t;
    g_mode = mode; g_call = call; g_closing = 0; g_opens = 0; g_packets = 0;
    g_rate = 16000; g_channels = 1; g_frames = 320; g_codec = 0;
    pthread_create(&t, 0, mic_thread, 0);
    while (ms_now() < end)
        usleep(200);
    g_closing = 1;
    pthread_join(t, 0);
}
static void ok(const char* w, int y) { if (!y) { printf("WRONG: %s (%s, %u channels, opened %u times)\n", w, g_endpoint, g_ch, g_opens); ++g_bad; } }
int main(void)
{
    unsetenv("NBT_CALL_MIC");
    run(0, 1, 3000); ok("not asked for: the usual one", !car() && g_ch == 4 && g_opens == 1);
    setenv("NBT_CALL_MIC", "/output_mono_MIC_Prepro", 1);
    run(0, 0, 3000); ok("Siri: the usual one", !car() && g_opens == 1);
    run(0, 1, 30000); ok("a call: the car's", car() && g_ch == 1 && g_opens == 1);
    run(1, 1, 8000); ok("not to be opened: the usual one", !car() && g_ch == 4);
    run(2, 1, 8000); ok("nothing comes: the usual one", !car() && g_ch == 4);
    run(3, 1, 8000); ok("silent: the usual one", !car() && g_ch == 4 && g_opens == 2);
    setenv("NBT_CALL_MIC", "1", 1);
    run(0, 1, 1000); ok("no endpoint: the usual one", !car());
    printf(g_bad ? "FAILED (%d)\n" : "the microphone for calls OK\n", g_bad);
    return g_bad != 0;
}
