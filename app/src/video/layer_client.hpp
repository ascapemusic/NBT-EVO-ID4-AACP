// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_VIDEO_LAYER_CLIENT_HPP
#define NBT_VIDEO_LAYER_CLIENT_HPP

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

namespace nbt {

// LayerManager through its own client library, for showing and hiding Android Auto's surface on iDrive 4 in one
// committed step. LayerManagerControl does the same with one process of about 37 ms for each setting: 0.25 s to show
// (car 2026-12-15). An error: false, and the caller uses LayerManagerControl for that step; after three in a row always.
// One alone is normal: hiding a surface that does not exist (yet) is error 2 from the commit.
// Signatures read from the unit's libilmClient.gpp.so.1 (2015); opacity is a double there. Main thread only.
class LayerClient {
    typedef int (*NoArgs)();
    typedef int (*SetInt)(unsigned, unsigned);
    typedef int (*SetOpacity)(unsigned, double);
    typedef int (*SetRect)(unsigned, unsigned, unsigned, unsigned, unsigned);
    typedef int (*SetOrder)(unsigned, const unsigned*, unsigned);
    typedef int (*GetOrder)(unsigned, int*, unsigned**);
    void* lib_;
    int state_;          // 0 not tried, 1 in use, -1 given up
    int failed_;         // in a row
    NoArgs commit_;
    SetInt visibility_;
    SetOpacity opacity_;
    SetRect source_, destination_;
    SetOrder setOrder_;
    GetOrder getOrder_;

public:
    enum { kMax = 8 };
    static const unsigned kLayer = 0x80000000u;

    LayerClient() : lib_(NULL), state_(0), failed_(0), commit_(NULL), visibility_(NULL), opacity_(NULL), source_(NULL),
        destination_(NULL), setOrder_(NULL), getOrder_(NULL) {}

    bool ready() {
        if (state_) return state_ > 0;
        state_ = -1;
        const char* e = getenv("NBT_LM_DIRECT");
        if (e && *e == '0') return false;
        lib_ = dlopen("/opt/sys/lib/libilmClient.gpp.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!lib_) { printf("[LayerClient] %s: LayerManagerControl is used\n", dlerror()); return false; }
        NoArgs init = (NoArgs)dlsym(lib_, "ilm_init");
        commit_ = (NoArgs)dlsym(lib_, "ilm_commitChanges");
        visibility_ = (SetInt)dlsym(lib_, "ilm_surfaceSetVisibility");
        opacity_ = (SetOpacity)dlsym(lib_, "ilm_surfaceSetOpacity");
        source_ = (SetRect)dlsym(lib_, "ilm_surfaceSetSourceRectangle");
        destination_ = (SetRect)dlsym(lib_, "ilm_surfaceSetDestinationRectangle");
        setOrder_ = (SetOrder)dlsym(lib_, "ilm_layerSetRenderOrder");
        getOrder_ = (GetOrder)dlsym(lib_, "ilm_getSurfaceIDsOnLayer");
        if (!init || !commit_ || !visibility_ || !opacity_ || !source_ || !destination_ || !setOrder_ || !getOrder_) return false;
        const int r = init();
        if (r) { printf("[LayerClient] ilm_init: %d: LayerManagerControl is used\n", r); return false; }
        state_ = 1;
        return true;
    }

    // The surface on top of iDrive's layer (below `overlay`, when > 0) with these regions. `n` > 0: the order found before.
    bool show(int surface, int overlay, int sx, int sy, int sw, int sh, int dw, int dh, unsigned* out, int* n) {
        return ready() && order(surface, overlay, true, out, n) &&
               ok(source_(surface, sx, sy, sw, sh), "source") && ok(destination_(surface, 0, 0, dw, dh), "destination") &&
               ok(opacity_(surface, 1.0), "opacity") && ok(visibility_(surface, 1), "visibility") &&
               ok(setOrder_(kLayer, out, *n), "order") && ok(commit_(), "commit") && done();
    }

    bool hide(int surface, int overlay, unsigned* out, int* n) {
        return ready() && ok(visibility_(surface, 0), "visibility") && ok(commit_(), "commit") &&   // the picture first
               order(surface, overlay, false, out, n) && ok(setOrder_(kLayer, out, *n), "order") && ok(commit_(), "commit") &&
               done();
    }

private:
    bool done() { failed_ = 0; return true; }
    bool ok(int r, const char* what) {
        if (!r) return true;
        if (++failed_ >= 3) state_ = -1;
        printf("[LayerClient] %s: error %d: LayerManagerControl is used %s\n", what, r,
               state_ < 0 ? "from now on" : "this time");
        return false;
    }

    // What others have in the layer stays, as dceRenderOrder() does it.
    bool order(int surface, int overlay, bool shown, unsigned* out, int* n) {
        int count = 0;
        unsigned* ids = NULL;
        if (!ok(getOrder_(kLayer, &count, &ids), "reading the order")) return false;
        *n = 0;
        if (shown && overlay > 0) out[(*n)++] = (unsigned)overlay;
        if (shown) out[(*n)++] = (unsigned)surface;
        bool others = false;
        for (int i = 0; i < count && ids && *n < kMax; ++i)
            if (ids[i] != (unsigned)surface && (overlay <= 0 || ids[i] != (unsigned)overlay)) { out[(*n)++] = ids[i]; others = true; }
        free(ids);
        if (!others && *n < kMax) out[(*n)++] = 256;      // iDrive's own surface
        return true;
    }

    LayerClient(const LayerClient&);
    LayerClient& operator=(const LayerClient&);
};

} // namespace nbt
#endif
