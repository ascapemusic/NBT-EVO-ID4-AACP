// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Volume bar: a QNX Screen window on LayerManager surface 1281 of its own, drawn full-panel with a fully transparent
// background, so only the bar is opaque and the phone's picture shows through everywhere else.
#include "volume_osd.hpp"
#include "aa_volume_bar.hpp"

#include "screen_video.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>

namespace nbt {

namespace {

const int kHideMs = 1400;

const int kNoBar = -1;

// Paints the next of the two buffers with the bar at `level` (or kNoBar: nothing) and posts it; returns
// screen_post_window's result.
int postBar(screen_window_t win, void* const* bufs, void* const* ptrs, int& frame, int w, int h, int level, bool carplay) {
    BarCanvas cv;
    cv.px = (uint32_t*)ptrs[frame % 2];
    cv.w = w;
    cv.h = h;
    cv.stride = w;
    if (level == kNoBar) memset(cv.px, 0, (size_t)w * (size_t)h * sizeof(uint32_t));
    else aaBarPaint(cv, level, carplay);
    int rect[4] = { 0, 0, w, h };
    const int rc = screen_post_window(win, (screen_buffer_t)bufs[frame % 2], 1, rect, 0);
    ++frame;
    return rc;
}

// Surface 1281 as LayerManager creates it has an EMPTY source region and visibility 0, and is on no layer
// (osd1281probe: "source region: x=0, y=0, w=0, h=0" until set). Give it the panel as source and destination and make it
// visible; whether it is drawn is then decided by the layer's render order alone (VideoManager). Returns the
// native surface LayerManager reports for it: <= 0 or 4294967295 = no window bound (yet), -1 = no answer.
long long lmSetupBarSurface(int id, int w, int h) {
    const char* const L = "/opt/sys/bin/LayerManagerControl";
    char cmd[640];
    snprintf(cmd, sizeof(cmd),
             "%s set surface %d source region 0 0 %d %d 2>/dev/null; "
             "%s set surface %d destination region 0 0 %d %d 2>/dev/null; "
             "%s set surface %d visibility 1 2>/dev/null; "
             "%s get surface %d 2>&1",
             L, id, w, h, L, id, w, h, L, id, L, id);
    FILE* p = popen(cmd, "r");
    if (!p) return -1;
    char line[256];
    long long native = -1;
    while (fgets(line, sizeof(line), p)) {
        const char* k = strstr(line, "native surface:");
        if (k) native = strtoll(k + 15, NULL, 10);
    }
    pclose(p);
    return native;
}

} // namespace

const int VolumeOsd::kSurfaceId;

VolumeOsd::VolumeOsd() : panelW_(1280), panelH_(480), running_(false), ready_(false), level_(100), dirty_(false),
                         shown_(true), carplay_(false), surfaceReady_(false) {}

VolumeOsd::~VolumeOsd() { stop(); }

void* VolumeOsd::threadThunk(void* self) {
    static_cast<VolumeOsd*>(self)->loop();
    return 0;
}

bool VolumeOsd::start(int panelW, int panelH) {
    // A level from before this window existed (the car reports one at start-up) must not show a bar at once.
    dirty_ = false;
    surfaceReady_ = false;
    panelW_ = panelW;
    panelH_ = panelH;
    pthread_t t;
    running_ = true;
    if (pthread_create(&t, NULL, &VolumeOsd::threadThunk, this) != 0) {
        running_ = false;
        printf("[VolOsd] could not start the drawing thread\n");
        return false;
    }
    pthread_detach(t);
    for (int i = 0; i < 20 && !ready_ && running_; ++i) usleep(10 * 1000);
    printf("[VolOsd] %s\n", ready_ ? "window up (panel-sized, transparent background)"
                                   : "no window: the volume bar will not appear");
    return ready_;
}

void VolumeOsd::stop() {
    if (!running_) return;
    running_ = false;
    // Wait for the drawing thread to destroy the window (surface 1281 then has no window bound).
    for (int i = 0; i < 50 && ready_; ++i) usleep(10 * 1000);
    usleep(20 * 1000);
}

void VolumeOsd::setLevel(int pct) {
    level_ = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    dirty_ = true;
}

void VolumeOsd::setCarplay(bool on) { carplay_ = on; }

void VolumeOsd::setShown(bool shown) { shown_ = shown; }

void VolumeOsd::loop() {
    const int w = panelW_, h = panelH_;

    // A top-level window named "1281", drawn at FULL panel size with a transparent background.
    //   * LayerManagerService reads a window's id string on its first post, finds the surface with that number or CREATES
    //     it, and binds the window to it.
    //   * Named "1280" it would take a surface that is not ours. A non-numeric name is never drawn: it names no surface.
    //   * Panel-sized because a small buffer in a full-panel surface shows a grey wash outside the painted part.
    // No z-order and no VISIBLE property; LayerManager alone decides what is drawn.
    screen_context_t ctx = 0;
    screen_window_t win = 0;
    if (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT) != 0) {
        printf("[VolOsd] screen_create_context failed errno=%d\n", errno);
        running_ = false;
        return;
    }
    if (screen_create_window_type(&win, ctx, SCREEN_APPLICATION_WINDOW) != 0) {
        printf("[VolOsd] screen_create_window_type failed errno=%d\n", errno);
        running_ = false;
        return;
    }
    // The id string is a LayerManager surface name, not a resolution: it does not change with the panel.
    char idstr[12];
    snprintf(idstr, sizeof(idstr), "%d", kSurfaceId);
    screen_set_window_property_cv(win, SCREEN_PROPERTY_ID_STRING, (int)strlen(idstr), idstr);

    int usage = SCREEN_USAGE_NATIVE | SCREEN_USAGE_WRITE;
    screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage);
    int format = SCREEN_FORMAT_RGBA8888;
    screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &format);
    int size[2] = { w, h };
    screen_set_window_property_iv(win, SCREEN_PROPERTY_SOURCE_SIZE, size);
    int pos[2] = { 0, 0 };
    screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos);
    // No SCREEN_PROPERTY_TRANSPARENCY here on purpose: the tree's screen_video.h numbers properties for this unit's
    // Screen and carries no transparency constant, so a guessed value would set a different property. Setting
    // SCREEN_PROPERTY_FORMAT to an alpha format already implies SCREEN_TRANSPARENCY_SOURCE_OVER.

    if (screen_create_window_buffers(win, 2) != 0) {
        printf("[VolOsd] screen_create_window_buffers failed errno=%d\n", errno);
        screen_destroy_window(win);
        running_ = false;
        return;
    }

    void* bufs[2] = { 0, 0 };
    screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, bufs);
    if (!bufs[0] || !bufs[1]) {
        printf("[VolOsd] no render buffers\n");
        screen_destroy_window(win);
        running_ = false;
        return;
    }

    // Only the pixel pointer is queried: screen_get_buffer_property_iv is declared in the tree's header but is
    // not exported by the unit's libscreen, so the stride is taken as the window width, as test_display.cpp does.
    void* ptrs[2] = { 0, 0 };
    for (int i = 0; i < 2; ++i) {
        screen_get_buffer_property_pv((screen_buffer_t)bufs[i], SCREEN_PROPERTY_POINTER, &ptrs[i]);
    }
    if (!ptrs[0] || !ptrs[1]) {
        printf("[VolOsd] no buffer pointers\n");
        screen_destroy_window(win);
        running_ = false;
        return;
    }

    ready_ = true;

    int cur = -1;
    int frame = 0;
    uint64_t shown_at_ms = 0;
    bool shown = false;
    int ms = 0;
    bool firstBar = true;
    bool aaOn = true;           // what the drawing follows now

    // An empty (transparent) frame at once: the first post is what makes LayerManager create surface 1281.
    {
        const int rc = postBar(win, bufs, ptrs, frame, w, h, kNoBar, false);
        printf("[VolOsd] window \"%s\" posted an empty frame (rc=%d errno=%d): LayerManager makes surface %d from it\n",
               idstr, rc, rc ? errno : 0, kSurfaceId);
    }
    for (int tries = 0; running_ && !surfaceReady_ && tries < 10; ++tries) {
        usleep(300 * 1000);
        const long long native = lmSetupBarSurface(kSurfaceId, w, h);
        if (native > 0 && native != 4294967295LL) {
            surfaceReady_ = true;
            printf("[VolOsd] LayerManager surface %d ready (native surface %lld, %dx%d, visibility 1): the bar goes on "
                   "top of the picture while that is shown\n", kSurfaceId, native, w, h);
        }
    }
    if (running_ && !surfaceReady_)
        printf("[VolOsd] LayerManager made no surface %d for the bar's window within 3 s: no volume bar this time\n",
               kSurfaceId);

    while (running_) {
        const bool aa = shown_;
        if (aa != aaOn) {
            aaOn = aa;
            if (!aa) {
                // The picture stepped aside: the layer's hide order already took the surface away. Clear a bar that
                // was up, so it is not still there when the picture comes back.
                if (shown) postBar(win, bufs, ptrs, frame, w, h, kNoBar, false);
                dirty_ = false;
                shown = false;
                cur = -1;
            }
            printf("[VolOsd] %s with the picture\n", aa ? "back" : "hidden");
        }
        if (!aaOn) {
            dirty_ = false;     // a volume change while iDrive has the screen: iDrive shows its own bar
            usleep(100 * 1000);
            ms += 100;
            continue;
        }
        // dirty_ is cleared before the level is read: a change that lands in between sets it again for the next pass.
        const bool want = dirty_;
        if (want) dirty_ = false;
        const int lv = level_;
        if (want && lv != cur) {
            const int rc = postBar(win, bufs, ptrs, frame, w, h, lv, carplay_);
            if (firstBar) {
                firstBar = false;
                printf("[VolOsd] first bar: %d%% posted rc=%d errno=%d (surface %d %s)\n", lv, rc, rc ? errno : 0,
                       kSurfaceId, surfaceReady_ ? "ready" : "NOT ready: nothing on screen");
            }
            shown = true;
            cur = lv;
            shown_at_ms = (uint64_t)ms;
        } else if (want && shown) {
            // The same level reported again while the bar is up: nothing to redraw, it stays up from now.
            shown_at_ms = (uint64_t)ms;
        }
        if (shown && ((uint64_t)ms - shown_at_ms) >= (uint64_t)kHideMs) {
            // Clear the bar with a fully transparent frame; the surface stays in the layer's order (no LayerManager
            // call per volume change).
            postBar(win, bufs, ptrs, frame, w, h, kNoBar, false);
            shown = false;
            cur = -1;
        }
        usleep(100 * 1000);   // 10 Hz is plenty for a bar
        ms += 100;
    }

    surfaceReady_ = false;
    screen_destroy_window(win);
    ready_ = false;
}
} // namespace nbt
