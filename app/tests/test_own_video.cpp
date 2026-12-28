// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test of the iDrive 4 video path: VideoManager and DcePlayer against a stand-in for the decoder, libscreen and
// LayerManagerControl. Checks what protects the reversing camera (no window while blocked), which buffers are reused,
// and what happens when the decoder reports errors.
#include <assert.h>
#include <dlfcn.h>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <vector>

#include "dce_abi.h"
#include "screen_video.h"

// ---- decoder ----
static int g_rows = 720;                 // the picture height VideoManager has to open for: CarPlay sends 480
static int g_engines, g_codecs, g_windows, g_contexts, g_allocs;
static volatile int g_calls, g_posts, g_failNext, g_damageNext, g_noEngine;
static std::set<int> g_locked;          // what the panel may still read
static int g_lastPost = -1, g_ref = -1;
static std::string g_lastInput;
static void (*g_onPicture)(const std::string&);
static uint8_t* g_input;

void* Engine_open(const char*, void*, int32_t* e) { if (g_noEngine) { *e = 1; return NULL; } ++g_engines; return &g_engines; }
void Engine_close(void*) { assert(!g_codecs); --g_engines; }
void* VIDDEC3_create(void*, const char* name, DceParams* p) {
    assert(!strcmp(name, "ivahd_h264dec") && p->size == 148 && p->maxWidth == 1280 && p->maxHeight == g_rows);
    ++g_codecs; g_ref = -1; return &g_codecs;
}
int32_t VIDDEC3_control(void*, int32_t cmd, DceDynParams*, DceStatus*) { if (cmd == XDM_FLUSH) g_ref = -1; return 0; }
int32_t VIDDEC3_process(void*, DceBufDesc* in, DceBufDesc* out, DceInArgs* ia, DceOutArgs* oa) {
    memset(oa->outputID, 0, sizeof(oa->outputID)); memset(oa->freeBufID, 0, sizeof(oa->freeBufID));
    oa->extendedError = 0;
    if (!in->numBufs) return -1;                                   // drained
    ++g_calls;
    const int id = ia->inputID;
    assert(id >= 1 && id <= 6 && !g_locked.count(id - 1) && id - 1 != g_ref);      // not on the panel, not a reference
    assert(out->descs[0].buf == (uint32_t)(0x1000 * id) && out->descs[0].memType == 1 && out->descs[1].memType == 2);
    assert(out->descs[0].unused == g_rows + 96 && out->descs[1].unused == (g_rows + 96) / 2);
    g_lastInput.assign((char*)g_input, ia->numBytes);
    if (g_onPicture) g_onPicture(g_lastInput);
    if (g_failNext) { --g_failNext; oa->extendedError = 0x8000; return -1; }
    if (g_damageNext) { --g_damageNext; oa->extendedError = 0x100; }
    oa->outputID[0] = id;
    if (g_ref >= 0) oa->freeBufID[0] = g_ref + 1;                  // the previous picture was the only reference
    g_ref = id - 1;
    return 0;
}
void VIDDEC3_delete(void*) { --g_codecs; }
void* dce_alloc(int n) { ++g_allocs; return malloc(n); }
void dce_free(void* p) { --g_allocs; free(p); }
void* MemMgr_Alloc(MemBlock* b, int) { ++g_allocs; return g_input = (uint8_t*)malloc(b->len); }
int MemMgr_Free(void* p) { --g_allocs; free(p); g_input = NULL; return 0; }
int MemMgr_IsMapped(void*) { return 1; }

// ---- libscreen: one window with 6 buffers of 4096 x 1224 ----
static uint8_t* g_pixels[6];
uint32_t TilerMem_VirtToPhys(void* p) {
    for (int i = 0; i < 6; ++i) {
        if (p == g_pixels[i]) return 0x1000 * (i + 1);
        if (p == g_pixels[i] + 4096 * (g_rows + 96)) return 0x1000 * (i + 1) + 0x800;
    }
    return 1;
}
extern "C" {
int screen_create_context(screen_context_t* c, int) { ++g_contexts; *c = &g_contexts; return 0; }
int screen_destroy_context(screen_context_t) { --g_contexts; return 0; }
int screen_create_window(screen_window_t* w, screen_context_t) { ++g_windows; *w = &g_windows; return 0; }
int screen_create_window_type(screen_window_t*, screen_context_t, int) { abort(); }
int screen_destroy_window(screen_window_t) { assert(!g_codecs); --g_windows; g_locked.clear(); g_lastPost = -1; return 0; }
int screen_create_window_group(screen_window_t, const char*) { abort(); }
int screen_create_window_buffers(screen_window_t, int n) { assert(n == 6); return 0; }
int screen_get_context_property_iv(screen_context_t, int, int* v) { *v = 1; return 0; }
int screen_get_context_property_pv(screen_context_t, int, void** v) { *v = &g_contexts; return 0; }
int screen_set_window_property_iv(screen_window_t, int, const int*) { return 0; }
int screen_set_window_property_cv(screen_window_t, int, int, const char* s) { assert(!strcmp(s, "1282")); return 0; }
int screen_set_window_property_pv(screen_window_t, int, void**) { return 0; }
int screen_get_window_property_pv(screen_window_t, int, void** v) { for (int i = 0; i < 6; ++i) v[i] = &g_pixels[i]; return 0; }
int screen_get_window_property_iv(screen_window_t, int, int*) { return -1; }
int screen_get_window_property_cv(screen_window_t, int, int, char*) { return -1; }
int screen_get_buffer_property_pv(screen_buffer_t b, int, void** v) { *v = *(uint8_t**)b; return 0; }
int screen_get_buffer_property_iv(screen_buffer_t, int p, int* v) {
    if (p == 44) v[0] = 4096; else if (p == 33) { v[0] = 0; v[1] = 4096 * (g_rows + 96); v[2] = 0; }
    return 0;
}
int screen_fill(screen_context_t, screen_buffer_t, const int*) { return 0; }
int screen_post_window(screen_window_t, screen_buffer_t b, int, const int* r, int) {
    const int i = (int)((uint8_t**)b - g_pixels);
    assert(r[2] == 1408 && r[3] == g_rows + 96);
    g_locked.clear();
    if (g_lastPost >= 0) g_locked.insert(g_lastPost);
    g_locked.insert(i);
    g_lastPost = i;
    ++g_posts;
    return 0;
}
int screen_create_event(screen_event_t*) { return -1; }
int screen_get_event(screen_context_t, screen_event_t, uint64_t) { return -1; }
int screen_get_event_property_iv(screen_event_t, int, int*) { return -1; }
int screen_get_event_property_pv(screen_event_t, int, void**) { return -1; }
}

// ---- LayerManagerControl ----
static std::string g_order = "1282(0x502), 256(0x100),", g_lmLog;     // as a killed nbt-aad leaves it
static bool g_surface = true;
static int g_lmVisible = 1;
static void lm(const std::string& c) {
    g_lmLog += c + "\n";
    if (c.find("surface 1282 visibility 1") != std::string::npos) g_lmVisible = 1;
    if (c.find("surface 1282 visibility 0") != std::string::npos) g_lmVisible = 0;
    const size_t p = c.find("render order ");
    if (p != std::string::npos) {
        const std::string o = c.substr(p + 13, c.find(' ', p + 13) - p - 13);
        g_order = o == "0x502,0x100" ? "1282(0x502), 256(0x100)," : o == "0x100" ? "256(0x100)," : "?" + o;
    }
}
static int fakeSystem(const char* c) { lm(c); return 0; }
static FILE* fakePopen(const char* c, const char*) {
    lm(c);
    std::string out = " - surface render order: " + g_order + "\n";
    if (strstr(c, "get surface")) out = std::string(" - native surface: ") + (g_surface && g_windows ? "77" : "4294967295") + "\n";
    FILE* f = tmpfile();
    fwrite(out.data(), 1, out.size(), f);
    rewind(f);
    return f;
}
// ---- LayerManager's client library (NBT_LM_DIRECT): the same layer as the commands above ----
static int g_ilm, g_ilmCalls, g_ilmFail;
static std::vector<unsigned> g_ilmOrder;
static int ilmInit() { return 0; }
static int ilmCommit() { ++g_ilmCalls; if (g_ilmOrder.size()) g_order = g_ilmOrder.size() == 2 ? "1282(0x502), 256(0x100)," : "256(0x100),"; return 0; }
static int ilmVisible(unsigned s, unsigned v) { assert(s == 1282); if (g_ilmFail) return g_ilmFail; g_lmVisible = (int)v; return 0; }
static int ilmOpacity(unsigned s, double o) { assert(s == 1282 && o == 1.0); return 0; }
static int ilmSource(unsigned, unsigned x, unsigned y, unsigned w, unsigned h) { assert(x == 32 && y == 24 && w == 1280 && h == 480); return 0; }
static int ilmDest(unsigned, unsigned x, unsigned y, unsigned w, unsigned h) { assert(!x && !y && w == 1280 && h == 480); return 0; }
static int ilmSetOrder(unsigned l, const unsigned* ids, unsigned n) { assert(l == 0x80000000u); g_ilmOrder.assign(ids, ids + n); return 0; }
static int ilmGetOrder(unsigned, int* n, unsigned** ids) {
    const bool ours = g_order.find("1282") != std::string::npos;
    *ids = (unsigned*)malloc(8);
    *n = 0;
    if (ours) (*ids)[(*n)++] = 1282;
    (*ids)[(*n)++] = 256;
    return 0;
}
static void* fakeDlopen(const char* n, int) { if (strstr(n, "libilm")) return g_ilm ? (void*)&g_ilm : NULL; return strstr(n, "libdce") || strstr(n, "libmemmgr") ? (void*)&g_engines : NULL; }
static void* fakeDlsym(void*, const char* n) {
#define F(f) if (!strcmp(n, #f)) return (void*)&f
    F(Engine_open); F(Engine_close); F(VIDDEC3_create); F(VIDDEC3_control); F(VIDDEC3_process); F(VIDDEC3_delete);
#define L(s, f) if (!strcmp(n, s)) return (void*)&f
    L("ilm_init", ilmInit); L("ilm_commitChanges", ilmCommit); L("ilm_surfaceSetVisibility", ilmVisible);
    L("ilm_surfaceSetOpacity", ilmOpacity); L("ilm_surfaceSetSourceRectangle", ilmSource);
    L("ilm_surfaceSetDestinationRectangle", ilmDest); L("ilm_layerSetRenderOrder", ilmSetOrder);
    L("ilm_getSurfaceIDsOnLayer", ilmGetOrder);
#undef L
    F(dce_alloc); F(dce_free); F(MemMgr_Alloc); F(MemMgr_Free); F(MemMgr_IsMapped); F(TilerMem_VirtToPhys);
#undef F
    return NULL;
}
#define dlopen fakeDlopen
#define dlsym fakeDlsym
#define system fakeSystem
#define popen fakePopen
#define pclose fclose
#include "../src/video/dce_player.cpp"
#include "../src/video_manager.cpp"

// The iDrive 6 path's renderer: never started here.
namespace nbt { namespace mmr {
bool Launcher::adopt() { return false; }
bool Launcher::start() { abort(); }
bool Launcher::alive() { return false; }
void Launcher::stop() {}
int Launcher::findRunning() { return 0; }
int Launcher::findCarPlayHelper() { return 0; }
} }

static const uint8_t kConfig[] = { 0, 0, 0, 1, 0x67, 1, 2, 0, 0, 0, 1, 0x68, 3 };
static void frame(nbt::VideoManager& v, bool key) {
    const uint8_t d[] = { 0xAA, 0xBB, 0, 0, 0, 1, (uint8_t)(key ? 0x65 : 0x41), 0x88, 9 };
    std::vector<uint8_t> b(d, d + sizeof(d));
    const int before = g_calls;
    const bool taken = v.postVideoFrame(b, 2, sizeof(d) - 2) && !v.waitingForKeyframe();
    for (int i = 0; taken && i < 200 && g_calls == before; ++i) usleep(1000);
    usleep(2000);
}
// Pictures 20 ms apart that came unevenly (every 6th 30 ms late, the next one right behind it): when each reached the decoder.
static std::vector<long long> g_at;
static void noteTime(const std::string&) { g_at.push_back(monotonicUs()); }
static int uneven(const std::vector<long long>& t, int from) {
    int n = 0;
    for (size_t i = from; i < t.size(); ++i) { const long long d = t[i] - t[i - 1] - 20000; n += d > 10000 || d < -10000; }
    return n;
}
static void unevenLink(nbt::VideoManager& v, bool pts, int* in, int* out) {
    std::vector<long long> came;
    g_at.clear();
    g_onPicture = noteTime;
    const long long t0 = monotonicUs();
    for (int i = 0; i < 150; ++i) {
        const long long at = t0 + i * 20000 + (i % 6 == 5 ? 30000 : i % 6 == 0 && i ? 10000 : 0), now = monotonicUs();
        if (at > now) usleep((useconds_t)(at - now));
        const uint8_t d[] = { 0xAA, 0xBB, 0, 0, 0, 1, (uint8_t)(i ? 0x41 : 0x65), 0x88, 9 };
        std::vector<uint8_t> b(d, d + sizeof(d));
        came.push_back(monotonicUs());
        assert(v.postVideoFrame(b, 2, sizeof(d) - 2, pts ? 7000000 + i * 20000 : 0));
    }
    usleep(150000);
    g_onPicture = NULL;
    assert(g_at.size() == 150);
    for (int i = 0; i < 150; ++i) assert(g_at[i] >= came[i] && g_at[i] - came[i] < 90000);
    *in = uneven(came, 60);
    *out = uneven(g_at, 60);
}
static bool closed() { return !g_windows && !g_contexts && !g_codecs && !g_engines && !g_allocs; }

#ifndef NBT_OWN_VIDEO_LIB   // carplay_main_host.cpp uses only the stand-ins
int main() {
    for (int i = 0; i < 6; ++i) g_pixels[i] = (uint8_t*)malloc(4096 * 1224);
    nbt::VideoManager v;
    assert(v.init(1280, 480, 30) && v.ownDecoder() && !v.hasWindow());
    assert(g_order == "256(0x100)," && !g_lmVisible && closed());              // the leftover is gone, nothing is open

    // A phone connects: decoder and window open, nothing on screen before the first picture.
    assert(v.prepareForSession() && g_windows == 1 && v.postCodecConfig(kConfig, sizeof(kConfig)));
    v.setVisible(true); v.serviceAaSurface();
    assert(g_order == "256(0x100),");
    frame(v, true);
    assert(g_calls == 1 && g_lastInput.size() == sizeof(kConfig) + 7 && !memcmp(g_lastInput.data(), kConfig, sizeof(kConfig)));
    g_surface = false; v.serviceAaSurface();
    assert(g_order == "256(0x100),");                                          // LayerManager has no surface yet
    g_surface = true; v.serviceAaSurface();
    assert(g_order == "1282(0x502), 256(0x100)," && g_lmVisible);
    assert(g_lmLog.find("source region 32 24 1280 480") != std::string::npos);
    assert(g_lmLog.find("surface 256 visibility 0") == std::string::npos);
    for (int i = 0; i < 50; ++i) frame(v, false);                              // the stand-in checks the buffer choice
    assert(g_calls == 51 && g_posts == 52 && g_lastInput.size() == 7);

    // The picture for the Waze reader: the shown buffer without its border, none once the decoder is gone.
    static uint8_t y[1280 * 480], uv[1280 * 240];
    for (int r = 0; r < 816; ++r) for (int x = 0; x < 1408; ++x) g_pixels[g_lastPost][r * 4096 + x] = (uint8_t)(r + x);
    for (int r = 0; r < 408; ++r) for (int x = 0; x < 1408; ++x) g_pixels[g_lastPost][(816 + r) * 4096 + x] = (uint8_t)(r * 3 + x);
    assert(v.copyPicture(y, uv, 1280, 480) && y[0] == 56 && y[479 * 1280 + 1279] == (uint8_t)(24 + 479 + 32 + 1279));
    assert(uv[0] == 12 * 3 + 32 && uv[239 * 1280 + 1279] == (uint8_t)((12 + 239) * 3 + 32 + 1279));
    assert(!v.copyPicture(y, uv, 1280, 1080));

    // Reverse gear: off the screen, and nothing left that holds the video pipeline.
    v.setVisible(false);
    assert(g_order == "256(0x100)," && !g_lmVisible);
    v.setScreenBlocked(true);
    assert(closed() && v.decoderParked() && !v.copyPicture(y, uv, 1280, 480));
    assert(!v.prepareForSession() && closed() && v.decoderParked());           // also for a session that starts now
    frame(v, true);
    assert(g_calls == 51);

    // Out of reverse: a new decoder that starts with a keyframe.
    v.setScreenBlocked(false);
    assert(v.prepareForSession() && v.waitingForKeyframe() && !v.decoderParked());
    frame(v, false); assert(g_calls == 51);
    frame(v, true); assert(g_calls == 52);
    v.setVisible(true); v.serviceAaSurface();
    assert(g_order == "1282(0x502), 256(0x100),");

    // A damaged picture asks for a keyframe; a failed decoder is taken off the screen and rebuilt.
    g_damageNext = 1; frame(v, false);
    assert(v.keyframeWanted()); v.clearKeyframeWanted();
    g_failNext = 1; frame(v, false);
    v.serviceAaSurface();
    assert(g_order == "256(0x100)," && closed() && v.decoderParked());
    assert(v.prepareForSession()); frame(v, true); v.serviceAaSurface();
    assert(g_order == "1282(0x502), 256(0x100),");

    // A decoder that cannot start is given up after a few attempts, until the next session.
    v.parkDecoder();
    g_noEngine = 1;
    int tries = 0;
    while (v.decoderParked() && tries < 20) { v.prepareForSession(); ++tries; }
    assert(tries < 20 && closed());
    g_noEngine = 0;
    assert(!v.prepareForSession());
    v.endSession();
    assert(v.prepareForSession());

    // An iPhone's CarPlay (480 rows) after Android Auto (720): the open decoder is for the wrong size and is rebuilt, the
    // next picture has to be a keyframe, the same part of the picture is shown; the same size again keeps the decoder.
    v.postCodecConfig(kConfig, sizeof(kConfig)); frame(v, true); v.setVisible(true); v.serviceAaSurface();
    assert(g_order == "1282(0x502), 256(0x100),");
    for (int turn = 0; turn < 3; ++turn) {
        v.endSession();
        const int want = turn == 1 ? 720 : 480;
        v.setStreamHeight(want == 480 ? 480 : 0);
        g_rows = want;                                                         // the stand-in checks every size with it
        assert(v.prepareForSession() && !v.decoderParked() && g_windows == 1 && g_codecs == 1 && v.waitingForKeyframe());
        assert(v.postCodecConfig(kConfig, sizeof(kConfig)));
        int calls = g_calls;
        frame(v, false); assert(g_calls == calls);
        g_lmLog.clear();
        frame(v, true); frame(v, false); v.serviceAaSurface();
        assert(g_calls == calls + 2 && g_order == "1282(0x502), 256(0x100),");
        assert(g_lmLog.find("source region") == std::string::npos || g_lmLog.find("source region 32 24 1280 480") != std::string::npos);
        assert(v.prepareForSession() && !v.waitingForKeyframe());              // nothing rebuilt
        v.setVisible(false); v.setScreenBlocked(true);                         // reverse gear during CarPlay
        assert(closed() && g_order == "256(0x100),");
        v.setScreenBlocked(false);
        assert(v.prepareForSession() && v.waitingForKeyframe());
        v.setVisible(true); frame(v, true); v.serviceAaSurface();
        assert(g_order == "1282(0x502), 256(0x100),");
    }
    g_rows = 720; v.endSession(); v.setStreamHeight(0);

    // Uneven pictures of Android Auto go on evenly; without the phone's time (CarPlay) or switched off at once.
    v.setVisible(false); v.parkDecoder();
    assert(v.prepareForSession() && v.postCodecConfig(kConfig, sizeof(kConfig)));
    int in, out;
    unevenLink(v, true, &in, &out);
    printf("uneven steps: %d as they came, %d as they went on\n", in, out);
    assert(in >= 25 && out * 2 < in);
    v.endSession();
    assert(v.prepareForSession() && v.postCodecConfig(kConfig, sizeof(kConfig)));
    unevenLink(v, false, &in, &out);
    printf("without time stamps: %d, %d\n", in, out);
    assert(in >= 25 && out >= 25);

    v.stop();
    assert(closed() && g_order == "256(0x100),");

    // The same layer through LayerManager's library: no command at all for showing and hiding; after an error the commands.
    g_ilm = 1; g_order = "1282(0x502), 256(0x100),"; g_lmVisible = 1; g_lmLog.clear();
    {
        nbt::VideoManager d;
        assert(d.init(1280, 480, 30) && g_order == "256(0x100)," && !g_lmVisible && g_ilmCalls == 2);
        assert(d.prepareForSession() && d.postCodecConfig(kConfig, sizeof(kConfig)));
        d.setVisible(true); frame(d, true); d.serviceAaSurface();
        assert(g_order == "1282(0x502), 256(0x100)," && g_lmVisible && g_ilmCalls == 3);
        assert(g_lmLog.find("set ") == std::string::npos);
        // one error: the commands for that step only; three in a row: from then on
        g_ilmFail = 5;
        d.setVisible(false);
        assert(g_order == "256(0x100)," && !g_lmVisible && g_lmLog.find("visibility 0") != std::string::npos);
        g_ilmFail = 0; g_lmLog.clear();
        d.setVisible(true); d.serviceAaSurface();
        assert(g_order == "1282(0x502), 256(0x100)," && g_lmVisible && g_ilmCalls == 4 && g_lmLog.find("set ") == std::string::npos);
        g_ilmFail = 5;
        d.setVisible(false); d.setVisible(true); d.serviceAaSurface(); d.setVisible(false);
        assert(g_order == "256(0x100)," && !g_lmVisible);
        g_ilmFail = 0;
        d.setVisible(true); d.serviceAaSurface();
        assert(g_order == "1282(0x502), 256(0x100)," && g_lmVisible && g_ilmCalls == 4);
        d.stop();
    }
    assert(closed());
    printf("test_own_video OK\n");
    return 0;
}
#endif
