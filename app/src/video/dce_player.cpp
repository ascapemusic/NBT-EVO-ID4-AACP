// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "video/dce_player.hpp"

#include "dce_abi.h"
#include "screen_video.h"
#include "video/dce_rules.hpp"

#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern "C" int screen_create_window(screen_window_t* win, screen_context_t ctx);

namespace nbt {

namespace {

// Property numbers of the unit's libscreen.so.1, where screen_video.h has none or another meaning.
enum { kBufferSize = 5, kPipeline = 17, kPlanarOffsets = 33, kWindowSize = 40, kSourceSize = 42, kVisible = 51 };
enum { kUsage = 0x484, kFormatNv12 = 12, kVideoPipeline = 1, kTiledStride = 4096 };
enum { kStuckS = 10, kStatsMs = 60000 };

uint32_t nowMs() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    const uint32_t ms = (uint32_t)(t.tv_sec * 1000ull + t.tv_nsec / 1000000);
    return ms ? ms : 1;
}

void onStuck(int) {
    static const char m[] = "[DcePlayer] the video decoder does not answer: nbt-aad ends, iDrive gets the screen\n";
    if (write(1, m, sizeof(m) - 1) < 0) _exit(4);
    _exit(3);
}

// The libraries exist only on units that take this path, so they are loaded at run time.
struct Api {
    __typeof__(&::Engine_open) Engine_open;
    __typeof__(&::Engine_close) Engine_close;
    __typeof__(&::VIDDEC3_create) VIDDEC3_create;
    __typeof__(&::VIDDEC3_control) VIDDEC3_control;
    __typeof__(&::VIDDEC3_process) VIDDEC3_process;
    __typeof__(&::VIDDEC3_delete) VIDDEC3_delete;
    __typeof__(&::dce_alloc) dce_alloc;
    __typeof__(&::dce_free) dce_free;
    __typeof__(&::MemMgr_Alloc) MemMgr_Alloc;
    __typeof__(&::MemMgr_Free) MemMgr_Free;
    __typeof__(&::MemMgr_IsMapped) MemMgr_IsMapped;
    __typeof__(&::TilerMem_VirtToPhys) TilerMem_VirtToPhys;
};
Api api;

template <typename F> bool load(void* lib, const char* name, F& f) {
    f = (F)dlsym(lib, name);
    if (!f) printf("[DcePlayer] %s is missing on this unit\n", name);
    return f != NULL;
}

bool loadApi() {
    static int state = 0;   // 1 loaded, -1 not available
    if (state) return state > 0;
    state = -1;
    void* mem = dlopen("/lib/libmemmgr.so.1", RTLD_NOW | RTLD_GLOBAL);
    void* dce = mem ? dlopen("/lib/libdce.so.1", RTLD_NOW) : NULL;
    if (!dce) return false;
#define LOAD(lib, f) load(lib, #f, api.f)
    if (LOAD(dce, Engine_open) && LOAD(dce, Engine_close) && LOAD(dce, VIDDEC3_create) && LOAD(dce, VIDDEC3_control) &&
        LOAD(dce, VIDDEC3_process) && LOAD(dce, VIDDEC3_delete) && LOAD(dce, dce_alloc) && LOAD(dce, dce_free) &&
        LOAD(mem, MemMgr_Alloc) && LOAD(mem, MemMgr_Free) && LOAD(mem, MemMgr_IsMapped) &&
        LOAD(mem, TilerMem_VirtToPhys))
        state = 1;
#undef LOAD
    return state > 0;
}

template <typename T> bool allocArgs(T*& p) {   // the first word of every argument block is its size
    p = (T*)api.dce_alloc(sizeof(T));
    if (!p) return false;
    memset(p, 0, sizeof(T));
    *(int32_t*)p = sizeof(T);
    return true;
}
template <typename T> void freeArgs(T* p) { if (p) api.dce_free(p); }

}  // namespace

struct DcePlayer::Hw {
    void *engine, *codec;
    DceParams* par;
    DceDynParams* dyn;
    DceStatus* st;
    DceBufDesc *in, *out;
    DceInArgs* ia;
    DceOutArgs* oa;
    uint8_t* input;
    screen_context_t ctx;
    screen_window_t win;
    screen_buffer_t buf[kBufs];
    uint8_t *luma[kBufs], *chroma[kBufs];
};

DcePlayer::DcePlayer() : hw_(NULL), open_(false), shown_(0), startedMs_(0), bufW_(0), bufH_(0), inputMax_(0), onScreen_(-1) {
    pthread_mutex_init(&copy_, NULL);
    for (int i = 0; i < kBufs; ++i) used_[i] = 0;
}

static inline void barrier() {
#ifdef __arm__
    __asm__ __volatile__("dsb" : : : "memory");
#else
    __sync_synchronize();
#endif
}

// 8 aligned bytes at a time: what the video memory takes in any case
static void copyRows(uint8_t* to, const uint8_t* from, int w, int h) {
    for (int r = 0; r < h; ++r, to += w, from += kTiledStride) {
        const volatile uint64_t* s = (const volatile uint64_t*)from;
        uint64_t* d = (uint64_t*)to;
        for (int i = 0; i < w / 8; ++i) d[i] = s[i];
    }
}

bool DcePlayer::copyPicture(uint8_t* y, uint8_t* uv, int w, int h) {
    bool ok = false;
    pthread_mutex_lock(&copy_);
    const int b = onScreen_;
    if (open_ && shown_ && b >= 0 && w % 8 == 0 && w + kDcePadX <= bufW_ && h + kDcePadY <= bufH_) {
        const uint32_t used = used_[b];
        barrier();
        if (onScreen_ == b) {                        // else it may be in the decoder's hands already
            copyRows(y, hw_->luma[b] + kDcePadY * kTiledStride + kDcePadX, w, h);
            copyRows(uv, hw_->chroma[b] + kDcePadY / 2 * kTiledStride + kDcePadX, w, h / 2);
            barrier();
            ok = used_[b] == used;
        }
    }
    pthread_mutex_unlock(&copy_);
    return ok;
}

bool DcePlayer::available() { return loadApi(); }

uint32_t DcePlayer::busyMs() const {
    const uint32_t t = startedMs_;
    return t ? nowMs() - t : 0;
}

bool DcePlayer::openDecoder(int width, int height) {
    int32_t err = 0;
    const int w = dceAlign16(width), h = dceAlign16(height);
    hw_->engine = api.Engine_open("ivahd_vidsvr", NULL, &err);
    if (!hw_->engine) { printf("[DcePlayer] Engine_open failed: %d\n", (int)err); return false; }
    MemBlock m;
    memset(&m, 0, sizeof(m));
    m.pixelFormat = 4;
    m.len = inputMax_ = w * h * 3 / 2;
    hw_->input = (uint8_t*)api.MemMgr_Alloc(&m, 1);
    if (!hw_->input || !allocArgs(hw_->par) || !allocArgs(hw_->dyn) || !allocArgs(hw_->st) || !allocArgs(hw_->in) ||
        !allocArgs(hw_->out) || !allocArgs(hw_->ia) || !allocArgs(hw_->oa)) {
        printf("[DcePlayer] out of decoder memory\n");
        return false;
    }
    // BMW's values for H.264, with the low delay it also uses (displayDelay 0)
    DceParams* p = hw_->par;
    p->maxWidth = w; p->maxHeight = h;
    p->maxFrameRate = 30000; p->maxBitRate = 10000000;
    p->dataEndianness = 1; p->forceChromaFormat = 9;      // bytes; NV12
    p->inputDataMode = 3; p->outputDataMode = 3;          // whole pictures
    p->displayBufsMode = 1;
    p->metadataType[0] = p->metadataType[1] = p->metadataType[2] = -1;
    p->maxNumRefFrames = -1; p->errConcealmentMode = 1; p->temporalDirModePred = 1;
    p->presetLevelIdc = 12;
    hw_->codec = api.VIDDEC3_create(hw_->engine, "ivahd_h264dec", p);
    if (!hw_->codec) { printf("[DcePlayer] VIDDEC3_create failed\n"); return false; }
    hw_->dyn->newFrameFlag = 1;
    err = api.VIDDEC3_control(hw_->codec, XDM_SETPARAMS, hw_->dyn, hw_->st);
    if (err) printf("[DcePlayer] VIDDEC3_control failed: %d, 0x%08x\n", (int)err, (unsigned)hw_->st->extendedError);
    return err == 0;
}

#define SCREEN_TRY(call) do { if (call) { printf("[DcePlayer] %s: %s\n", #call, strerror(errno)); return false; } } while (0)

bool DcePlayer::openWindow(int panelW, int panelH, const char* windowId) {
    int v, n = 0, size[2];
    void* displays[8];
    Hw& w = *hw_;
    SCREEN_TRY(screen_create_context(&w.ctx, SCREEN_APPLICATION_CONTEXT));
    SCREEN_TRY(screen_create_window(&w.win, w.ctx));
    SCREEN_TRY(screen_get_context_property_iv(w.ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &n));
    if (n < 1 || n > 8) { printf("[DcePlayer] %d displays\n", n); return false; }
    SCREEN_TRY(screen_get_context_property_pv(w.ctx, SCREEN_PROPERTY_DISPLAYS, displays));
    SCREEN_TRY(screen_set_window_property_pv(w.win, SCREEN_PROPERTY_DISPLAY, &displays[0]));
    v = kUsage; SCREEN_TRY(screen_set_window_property_iv(w.win, SCREEN_PROPERTY_USAGE, &v));
    v = kFormatNv12; SCREEN_TRY(screen_set_window_property_iv(w.win, SCREEN_PROPERTY_FORMAT, &v));
    v = 0; SCREEN_TRY(screen_set_window_property_iv(w.win, kVisible, &v));   // LayerManager decides that
    SCREEN_TRY(screen_set_window_property_cv(w.win, SCREEN_PROPERTY_ID_STRING, strlen(windowId), windowId));
    v = kVideoPipeline; SCREEN_TRY(screen_set_window_property_iv(w.win, kPipeline, &v));
    size[0] = bufW_; size[1] = bufH_;
    SCREEN_TRY(screen_set_window_property_iv(w.win, kBufferSize, size));
    size[0] = panelW; size[1] = panelH;
    SCREEN_TRY(screen_set_window_property_iv(w.win, kWindowSize, size));
    SCREEN_TRY(screen_set_window_property_iv(w.win, kSourceSize, size));
    SCREEN_TRY(screen_create_window_buffers(w.win, kBufs));
    SCREEN_TRY(screen_get_window_property_pv(w.win, SCREEN_PROPERTY_RENDER_BUFFERS, w.buf));
    for (int i = 0; i < kBufs; ++i) {
        uint8_t* p = NULL;
        int offset[3] = { 0, 0, 0 }, stride = 0;
        SCREEN_TRY(screen_get_buffer_property_pv(w.buf[i], SCREEN_PROPERTY_POINTER, (void**)&p));
        SCREEN_TRY(screen_get_buffer_property_iv(w.buf[i], kPlanarOffsets, offset));
        SCREEN_TRY(screen_get_buffer_property_iv(w.buf[i], SCREEN_PROPERTY_STRIDE, &stride));
        // The decoder writes to physical addresses: anything but tiled video memory must stop here.
        if (!p || stride != kTiledStride || !api.MemMgr_IsMapped(p)) {
            printf("[DcePlayer] window buffer %d is no tiled video memory (%p, stride %d)\n", i, (void*)p, stride);
            return false;
        }
        w.luma[i] = p + offset[0];
        w.chroma[i] = p + offset[1];
    }
    // LayerManagerService makes the surface when the window posts for the first time. What is in the buffer does not
    // matter: VideoManager shows the surface with the first decoded picture. Painting the six buffers black took 0.43 s
    // of the 0.55 s to open (uncached memory, car 2026-12-15).
    const int rect[4] = { 0, 0, bufW_, bufH_ };
    SCREEN_TRY(screen_post_window(w.win, w.buf[0], 1, rect, 0));
    onScreen_ = 0;
    postedMs_ = nowMs();
    return true;
}

bool DcePlayer::newDecoder(int width, int height) {
    signal(SIGALRM, onStuck);
    alarm(kStuckS);
    hw_ = new Hw();
    bufW_ = dceBufferWidth(width);
    bufH_ = dceBufferHeight(height);
    const bool ok = openDecoder(width, height);
    alarm(0);
    return ok;
}

// As BMW does: flush, then empty calls until the decoder reports an error. It refers to no picture buffer afterwards.
void DcePlayer::drain() {
    Hw& w = *hw_;
    if (api.VIDDEC3_control(w.codec, XDM_FLUSH, w.dyn, w.st) != 0) return;
    for (int i = 0; i < 20; ++i) {
        w.in->numBufs = w.out->numBufs = 0;
        w.ia->numBytes = w.ia->inputID = 0;
        if (api.VIDDEC3_process(w.codec, w.in, w.out, w.ia, w.oa)) return;
    }
}

void DcePlayer::closeWindow() {
    Hw& w = *hw_;
    if (w.win) screen_destroy_window(w.win);
    if (w.ctx) screen_destroy_context(w.ctx);
    w.win = NULL;
    w.ctx = NULL;
    for (int i = 0; i < kBufs; ++i) { w.buf[i] = NULL; w.luma[i] = w.chroma[i] = NULL; }
}

bool DcePlayer::open(int width, int height, int panelW, int panelH, const char* windowId) {
    close();
    if (!loadApi()) return false;
    const uint32_t t0 = nowMs();
    const bool decoder = newDecoder(width, height);
    const uint32_t t1 = nowMs();
    signal(SIGALRM, onStuck);
    alarm(kStuckS);
    memset(held_, 0, sizeof(held_));
    onScreen_ = before_ = -1;
    shown_ = decoded_ = errors_ = decodeSum_ = decodeMax_ = postSum_ = postMax_ = 0;
    open_ = decoder && openWindow(panelW, panelH, windowId);
    alarm(0);
    if (!open_) {
        close();
        return false;
    }
    statsMs_ = nowMs();
    printf("[DcePlayer] hardware decoder ready: %dx%d in %d buffers of %dx%d, window '%s' (%u ms: "
           "decoder %u, window %u)\n", width, height, (int)kBufs, bufW_, bufH_, windowId, (unsigned)(statsMs_ - t0),
           (unsigned)(t1 - t0), (unsigned)(statsMs_ - t1));
    return true;
}

void DcePlayer::close() {
    if (!hw_) return;
    const uint32_t t0 = nowMs();
    const bool wasOpen = open_;
    if (wasOpen) logStats(true);
    pthread_mutex_lock(&copy_);                      // a copy under way ends first, none starts after it
    open_ = false;
    pthread_mutex_unlock(&copy_);
    alarm(kStuckS);
    Hw& w = *hw_;
    if (w.codec) {
        if (wasOpen && decoded_) drain();
        api.VIDDEC3_delete(w.codec);
    }
    closeWindow();
    if (w.input) api.MemMgr_Free(w.input);
    freeArgs(w.par); freeArgs(w.dyn); freeArgs(w.st); freeArgs(w.in); freeArgs(w.out); freeArgs(w.ia); freeArgs(w.oa);
    if (w.engine) api.Engine_close(w.engine);
    alarm(0);
    delete hw_;
    hw_ = NULL;
    if (wasOpen) printf("[DcePlayer] decoder and window closed (%u ms)\n", (unsigned)(nowMs() - t0));
}

// A buffer neither held by the decoder nor on the panel, -1 when there is none.
int DcePlayer::freeBuffer() {
    for (int i = 0; i < kBufs; ++i)
        if (!held_[i] && i != onScreen_ && i != before_) return i;
    if (before_ < 0 || held_[before_]) return -1;
    const uint32_t age = nowMs() - postedMs_;        // the panel lets go of it at the next refresh, within 17 ms
    if (age < 20) usleep((20 - age) * 1000);
    return before_;
}

DcePlayer::Result DcePlayer::decode(const uint8_t* config, size_t configLen, const uint8_t* data, size_t len) {
    if (!open_) return kFailed;
    const size_t total = configLen + len;
    if (!len || total > inputMax_) {
        printf("[DcePlayer] picture of %u bytes not usable\n", (unsigned)total);
        return kDamaged;
    }
    const uint32_t t0 = nowMs();
    startedMs_ = t0;
    const int b = freeBuffer();
    if (b < 0) {
        printf("[DcePlayer] the decoder holds every picture buffer\n");
        startedMs_ = 0;
        return kFailed;
    }
    Hw& w = *hw_;
    if (configLen) memcpy(w.input, config, configLen);
    memcpy(w.input + configLen, data, len);
    w.in->numBufs = 1;
    w.in->descs[0].buf = api.TilerMem_VirtToPhys(w.input);
    w.in->descs[0].bytes = total;
    w.out->numBufs = 2;                              // tiled 8 and 16 bit memory, given as width and height
    w.out->descs[0].buf = api.TilerMem_VirtToPhys(w.luma[b]);
    w.out->descs[0].memType = 1; w.out->descs[0].bytes = kTiledStride; w.out->descs[0].unused = bufH_;
    w.out->descs[1].buf = api.TilerMem_VirtToPhys(w.chroma[b]);
    w.out->descs[1].memType = 2; w.out->descs[1].bytes = kTiledStride / 2; w.out->descs[1].unused = bufH_ / 2;
    w.ia->numBytes = total;
    w.ia->inputID = b + 1;
    held_[b] = true;
    ++used_[b];                                      // a copy of it under way is no good any more (copyPicture)
#ifdef __arm__
    __asm__ __volatile__("dsb" : : : "memory");      // uncached memory: only the write buffer has to drain
#endif
    const int32_t err = api.VIDDEC3_process(w.codec, w.in, w.out, w.ia, w.oa);
    const uint32_t t1 = nowMs();
    ++decoded_;
    decodeSum_ += t1 - t0;
    if (t1 - t0 > decodeMax_) decodeMax_ = t1 - t0;
    Result result = kOk;
    if (err || w.oa->extendedError) {
        result = err && XDM_IS_FATAL(w.oa->extendedError) ? kFailed : kDamaged;
        if (++errors_ <= 20 || errors_ % 100 == 0)
            printf("[DcePlayer] picture %u: result %d, extended 0x%08x, %d of %u bytes used\n", (unsigned)decoded_, (int)err,
                   (unsigned)w.oa->extendedError, (int)w.oa->bytesConsumed, (unsigned)total);
    }
    for (int i = 0; i < 20 && w.oa->outputID[i]; ++i) {
        const int id = w.oa->outputID[i] - 1;
        if (id < 0 || id >= kBufs) continue;
        const int rect[4] = { 0, 0, bufW_, bufH_ };
        if (screen_post_window(w.win, w.buf[id], 1, rect, 0)) {
            printf("[DcePlayer] screen_post_window: %s\n", strerror(errno));
            result = kFailed;
            break;
        }
        before_ = onScreen_;
        onScreen_ = id;
        postedMs_ = nowMs();
        ++shown_;
    }
    for (int i = 0; i < 20 && w.oa->freeBufID[i]; ++i) {
        const int id = w.oa->freeBufID[i] - 1;
        if (id >= 0 && id < kBufs) held_[id] = false;
    }
    const uint32_t t2 = nowMs();
    postSum_ += t2 - t1;
    if (t2 - t1 > postMax_) postMax_ = t2 - t1;
    startedMs_ = 0;
    if (t2 - statsMs_ >= kStatsMs) logStats(false);
    return result;
}

void DcePlayer::logStats(bool last) {
    const uint32_t n = decoded_ ? decoded_ : 1;
    printf("[DcePlayer] %s%u pictures decoded, %u shown, %u with errors; decode %.1f ms average / %u longest, post %.1f / %u\n",
           last ? "total: " : "", (unsigned)decoded_, (unsigned)shown_, (unsigned)errors_, (double)decodeSum_ / n,
           (unsigned)decodeMax_, (double)postSum_ / n, (unsigned)postMax_);
    statsMs_ = nowMs();
}

} // namespace nbt
