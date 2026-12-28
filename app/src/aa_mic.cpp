// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The car's microphone for Android Auto: see aa_mic.hpp.
#include "aa_mic.hpp"
#include "aa_session.hpp"
#include "nbt_env.hpp"

#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace nbt {
namespace mic {
namespace {

// The library's request: the same as CarPlay's (carplay/cp_a2i.h). direction 1 = capture.
#pragma pack(push, 4)
struct A2iConfig {
    uint32_t magic, direction, one, buffers, buffer_bytes, channels, bytes_per_sample, rate, zero;
    const char* endpoint;
    uint32_t interleaved, zero2, zero3, cookie, timeout_ms, reserved[4];
};
#pragma pack(pop)
const uint32_t kCookieCapture = 0x0ABABABAu;   // the car's own setting for a capture: it starts when Start is called

struct Library {
    int (*open)(void**, const A2iConfig*);
    int (*start)(void*);
    int (*stop)(void*);
    int (*notification)(void*);
    int (*close)(void**);
    int (*buffer)(void*, void**, size_t*);
};
Library g_a2i;
bool g_loaded = false;

AASession* g_session = NULL;
pthread_t g_thread;
bool g_threadOn = false;
pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_c = PTHREAD_COND_INITIALIZER;
bool g_want = false, g_quit = false;           // guarded by g_m
unsigned g_asked = 0;                          // guarded by g_m: counts the phone's openings

const char* g_endpoint = "/output_multich_0";
unsigned g_rate = 22050, g_channels = 4;
int g_fixedGain = 0;

enum {
    kChunk = 256,               // samples per message to the phone, 16 ms
    kBufferBytes = 2048,
    kFirstMs = 800,             // nothing came since it was opened, or no more: opened again
    kAgainMs = 1500,
    kReopens = 20
};

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

template <class F> bool sym(void* lib, F& f, const char* name) {
    void* p = dlsym(lib, name);
    memcpy(&f, &p, sizeof(p));
    return p != NULL;
}

bool load() {
    if (g_loaded) return true;
    void* lib = dlopen("/opt/sys/lib/liba2i_client.so", RTLD_NOW);
    if (!lib) lib = dlopen("liba2i_client.so", RTLD_NOW);
    if (!lib) {
        printf("[Mic] %s\n", dlerror());
        return false;
    }
    g_loaded = sym(lib, g_a2i.open, "A2I_Client_Open") && sym(lib, g_a2i.start, "A2I_Client_Start") &&
               sym(lib, g_a2i.stop, "A2I_Client_Stop") && sym(lib, g_a2i.notification, "A2I_Client_GetNotification") &&
               sym(lib, g_a2i.close, "A2I_Client_Close") && sym(lib, g_a2i.buffer, "A2I_Client_GetBuffer");
    if (!g_loaded) printf("[Mic] the car's sound library lacks a function\n");
    return g_loaded;
}

bool wanted() {
    pthread_mutex_lock(&g_m);
    const bool w = g_want && !g_quit;
    pthread_mutex_unlock(&g_m);
    return w;
}

// Session thread: never blocks.
void onRequest(bool open, void*) {
    pthread_mutex_lock(&g_m);
    if (open && !g_want) ++g_asked;
    g_want = open;
    pthread_cond_broadcast(&g_c);
    pthread_mutex_unlock(&g_m);
}

void* openInput(int* result) {
    A2iConfig c;
    memset(&c, 0, sizeof(c));
    c.magic = 0x02000000;
    c.direction = 1;
    c.one = 1;
    c.buffers = 8;
    c.buffer_bytes = kBufferBytes;
    c.channels = g_channels;
    c.bytes_per_sample = 2;
    c.rate = g_rate;
    c.endpoint = g_endpoint;
    c.interleaved = g_channels > 1;
    c.cookie = kCookieCapture;
    c.timeout_ms = 2000;
    void* h = NULL;
    int r = g_a2i.open(&h, &c);
    if (!r && h && (r = g_a2i.start(h)) != 0) g_a2i.close(&h);
    *result = r;
    return r ? NULL : h;
}

void closeInput(void** h) {
    if (!*h) return;
    g_a2i.stop(*h);
    g_a2i.close(h);
    *h = NULL;
}

// One capture, while the phone keeps the microphone open.
void capture() {
    const uint32_t began = nowMs();
    int r = 0, reopened = 0;
    void* h = openInput(&r);
    printf("[Mic] the phone listens: %s, %u Hz, %u channels: %s (%d)\n", g_endpoint, g_rate, g_channels, h ? "open" : "NOT open", r);
    MicResampler resampler(g_rate, g_channels);
    MicGain gain(g_fixedGain);
    std::vector<int16_t> mono;
    int16_t piece[kChunk];
    unsigned n = 0, pieces = 0, reopenedAll = 0;
    int loudest = 0;                            // as the car gave it
    bool came = false;
    uint32_t lastMs = nowMs(), firstMs = 0;
    while (wanted()) {
        if (nowMs() - lastMs > (uint32_t)(came ? kAgainMs : kFirstMs)) {
            if (reopened >= kReopens) break;
            closeInput(&h);
            h = openInput(&r);
            ++reopened;
            ++reopenedAll;
            lastMs = nowMs();
            if (reopened <= 3) printf("[Mic] nothing came%s: opened again (%d)\n", came ? " any more" : "", r);
        }
        if (!h) { usleep(50000); continue; }
        if (g_a2i.notification(h)) { usleep(2000); continue; }
        void* data = NULL;
        size_t size = 0;
        if (g_a2i.buffer(h, &data, &size) || !data || !size) { usleep(2000); continue; }
        lastMs = nowMs();
        if (!came) firstMs = lastMs;
        came = true;
        reopened = 0;
        const size_t frames = size / (2 * g_channels);
        mono.resize(frames * MicResampler::kOutRate / g_rate + 2);
        const size_t got = resampler.run(static_cast<const int16_t*>(data), frames, &mono[0]);
        for (size_t i = 0; i < got; ++i) {
            piece[n++] = mono[i];
            if (n < kChunk) continue;
            n = 0;
            int peak = 0;
            for (unsigned k = 0; k < kChunk; ++k) {
                const int a = piece[k] < 0 ? -piece[k] : piece[k];
                if (a > peak) peak = a;
            }
            if (peak > loudest) loudest = peak;
            const float g = gain.next(peak);
            for (unsigned k = 0; k < kChunk; ++k) {
                float v = (float)piece[k] * g;
                if (v > 32767.0f) v = 32767.0f;
                if (v < -32768.0f) v = -32768.0f;
                piece[k] = (int16_t)v;
            }
            g_session->postMicData(reinterpret_cast<const uint8_t*>(piece), sizeof(piece));
            ++pieces;
        }
    }
    closeInput(&h);
    if (came)
        printf("[Mic] closed after %.1f s: %u pieces, the first after %u ms, loudest %d of 32767 from the car, amplified x%.1f at the "
               "end, opened again %u times\n", (nowMs() - began) / 1000.0, pieces, (unsigned)(firstMs - began), loudest,
               (double)gain.gain(), reopenedAll);
    else
        printf("[Mic] closed after %.1f s: NOTHING came from the car's microphone, opened again %u times\n",
               (nowMs() - began) / 1000.0, reopenedAll);
}

void* thread(void*) {
    unsigned served = 0;
    for (;;) {
        pthread_mutex_lock(&g_m);
        while (!g_quit && (!g_want || g_asked == served)) pthread_cond_wait(&g_c, &g_m);
        const bool quit = g_quit;
        served = g_asked;
        pthread_mutex_unlock(&g_m);
        if (quit) return NULL;
        capture();
    }
}

} // namespace

bool start(AASession& session) {
    if (envFlag("NBT_MIC") == 0) {
        printf("[Mic] off (NBT_MIC=0): the Assistant does not hear the car's microphone\n");
        return false;
    }
    if (g_threadOn) return true;
    if (!load()) return false;
    const char* e = getenv("NBT_MIC_ENDPOINT");
    if (e && *e) g_endpoint = e;
    g_rate = (unsigned)envRange("NBT_MIC_RATE", 22050, 8000, 96000);
    g_channels = (unsigned)envRange("NBT_MIC_CHANNELS", 4, 1, 8);
    g_fixedGain = (int)envRange("NBT_MIC_GAIN", 0, 0, 32);
    g_session = &session;
    g_want = g_quit = false;
    if (pthread_create(&g_thread, NULL, &thread, NULL) != 0) {
        printf("[Mic] no thread\n");
        return false;
    }
    g_threadOn = true;
    session.setMicRequestCallback(&onRequest, NULL);
    printf("[Mic] the car's microphone is there for the Assistant (%s)\n", g_endpoint);
    return true;
}

void stop() {
    if (!g_threadOn) return;
    pthread_mutex_lock(&g_m);
    g_quit = true;
    pthread_cond_broadcast(&g_c);
    pthread_mutex_unlock(&g_m);
    pthread_join(g_thread, NULL);
    g_threadOn = false;
}

} // namespace mic
} // namespace nbt
