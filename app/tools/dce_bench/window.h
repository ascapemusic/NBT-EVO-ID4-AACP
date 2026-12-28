// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// An NV12 window on the unit's hardware video layer whose buffers the decoder fills directly, and its place in the
// LayerManager scene. Window recipe and property numbers from BMW's EarlyVideoApp (the camera program) and
// LayerManagerService of NBTevo_D15252I. The unit ships no headers.
#ifndef DCE_BENCH_WINDOW_H
#define DCE_BENCH_WINDOW_H
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "dce_abi.h"

int screen_create_context(void** ctx, int flags);
int screen_destroy_context(void* ctx);
int screen_create_window(void** win, void* ctx);
int screen_destroy_window(void* win);
int screen_create_window_buffers(void* win, int count);
int screen_get_context_property_iv(void* ctx, int prop, int* val);
int screen_get_context_property_pv(void* ctx, int prop, void** val);
int screen_set_window_property_iv(void* win, int prop, const int* val);
int screen_set_window_property_pv(void* win, int prop, void** val);
int screen_set_window_property_cv(void* win, int prop, int len, const char* val);
int screen_get_window_property_pv(void* win, int prop, void** val);
int screen_get_buffer_property_iv(void* buf, int prop, int* val);
int screen_get_buffer_property_pv(void* buf, int prop, void** val);
int screen_post_window(void* win, void* buf, int count, const int* rects, int flags);

enum {
    SP_BUFFER_SIZE = 5, SP_DISPLAY = 11, SP_FORMAT = 14, SP_PIPELINE = 17, SP_ID_STRING = 20, SP_PLANAR_OFFSETS = 33,
    SP_POINTER = 34, SP_POSITION = 35, SP_RENDER_BUFFERS = 37, SP_SIZE = 40, SP_SOURCE_POSITION = 41,
    SP_SOURCE_SIZE = 42, SP_STRIDE = 44, SP_USAGE = 48, SP_VISIBLE = 51, SP_DISPLAY_COUNT = 59, SP_DISPLAYS = 60
};
enum { PANEL_W = 1280, PANEL_H = 480, WIN_BUFS = 6, TILED_STRIDE = 4096 };

#define LM "/opt/sys/bin/LayerManagerControl "
#define LM_LAYER "0x80000000"      // iDrive's layer; it holds only surface 256 from the factory
#define LM_OUT "/dev/shmem/dce_bench_lm.txt"

typedef struct {
    void *ctx, *win, *buf[WIN_BUFS];
    uint8_t *luma[WIN_BUFS], *chroma[WIN_BUFS];
    int surface, shown;
} Window;

// Runs a LayerManagerControl query and copies what follows `key` on its line; 0 when there is no such line.
static int lmGet(const char* query, const char* key, char* out, size_t size) {
    char line[512];
    int found = 0;
    FILE* f;
    snprintf(line, sizeof(line), LM "%s >" LM_OUT " 2>&1", query);
    system(line);
    f = fopen(LM_OUT, "r");
    while (f && !found && fgets(line, sizeof(line), f)) {
        const char* p = strstr(line, key);
        if (!p) continue;
        p += strlen(key);
        while (*p == ' ' || *p == '\t') ++p;
        snprintf(out, size, "%s", p);
        out[strcspn(out, "\r\n")] = 0;
        found = 1;
    }
    if (f) fclose(f);
    unlink(LM_OUT);
    return found;
}

// 1 when iDrive's layer holds exactly the surfaces of `want`, written the way LayerManagerControl prints them.
static int lmOrderIs(const char* want) {
    char got[256];
    if (!lmGet("get layer " LM_LAYER, "surface render order:", got, sizeof(got))) return 0;
    while (got[0] && strchr(" ,", got[strlen(got) - 1])) got[strlen(got) - 1] = 0;
    if (!strcmp(got, want)) return 1;
    printf("layer " LM_LAYER " holds: %s (expected %s)\n", got, want);
    return 0;
}

static void windowHide(Window* w) {
    char cmd[256];
    if (!w->shown) return;
    snprintf(cmd, sizeof(cmd), LM "set layer " LM_LAYER " render order 0x100; " LM "set surface %d visibility 0",
             w->surface);
    system(cmd);
    w->shown = 0;
    printf("iDrive's layer is %s\n", lmOrderIs("256(0x100)") ? "as before" : "NOT as before");
}

static void windowClose(Window* w) {
    windowHide(w);
    if (w->win) screen_destroy_window(w->win);
    if (w->ctx) screen_destroy_context(w->ctx);
    w->win = w->ctx = NULL;
}

#define WIN_TRY(call) do { if (call) { printf("%s: %s\n", #call, strerror(errno)); return 0; } } while (0)

// bufW x bufH: the decoder's padded picture. Nothing is visible yet when this returns.
static int windowOpen(Window* w, int surface, int bufW, int bufH) {
    int v, i, n = 0, size[2];
    char id[16], text[64];
    void* displays[8];
    memset(w, 0, sizeof(*w));
    w->surface = surface;
    if (!lmOrderIs("256(0x100)")) { printf("not the factory layer setup: stopping\n"); return 0; }
    snprintf(text, sizeof(text), "get surface %d", surface);
    if (lmGet(text, "native surface:", id, sizeof(id)) && strcmp(id, "4294967295")) {
        printf("surface %d is in use: stopping\n", surface);
        return 0;
    }
    WIN_TRY(screen_create_context(&w->ctx, 0));
    WIN_TRY(screen_create_window(&w->win, w->ctx));
    WIN_TRY(screen_get_context_property_iv(w->ctx, SP_DISPLAY_COUNT, &n));
    if (n < 1 || n > 8) { printf("%d displays\n", n); return 0; }
    WIN_TRY(screen_get_context_property_pv(w->ctx, SP_DISPLAYS, displays));
    WIN_TRY(screen_set_window_property_pv(w->win, SP_DISPLAY, &displays[0]));
    v = 0x484; WIN_TRY(screen_set_window_property_iv(w->win, SP_USAGE, &v));      // overlay, video, write
    v = 12; WIN_TRY(screen_set_window_property_iv(w->win, SP_FORMAT, &v));        // NV12
    v = 0; WIN_TRY(screen_set_window_property_iv(w->win, SP_VISIBLE, &v));
    snprintf(id, sizeof(id), "%d", surface);
    WIN_TRY(screen_set_window_property_cv(w->win, SP_ID_STRING, strlen(id), id));
    v = 1; WIN_TRY(screen_set_window_property_iv(w->win, SP_PIPELINE, &v));       // video1, see graphics.conf
    size[0] = bufW; size[1] = bufH;
    WIN_TRY(screen_set_window_property_iv(w->win, SP_BUFFER_SIZE, size));
    size[0] = PANEL_W; size[1] = PANEL_H;
    WIN_TRY(screen_set_window_property_iv(w->win, SP_SIZE, size));
    WIN_TRY(screen_set_window_property_iv(w->win, SP_SOURCE_SIZE, size));
    WIN_TRY(screen_create_window_buffers(w->win, WIN_BUFS));
    WIN_TRY(screen_get_window_property_pv(w->win, SP_RENDER_BUFFERS, w->buf));
    for (i = 0; i < WIN_BUFS; ++i) {
        uint8_t* p = NULL;
        int offset[3] = { 0, 0, 0 }, stride = 0, y;
        WIN_TRY(screen_get_buffer_property_pv(w->buf[i], SP_POINTER, (void**)&p));
        WIN_TRY(screen_get_buffer_property_iv(w->buf[i], SP_PLANAR_OFFSETS, offset));
        WIN_TRY(screen_get_buffer_property_iv(w->buf[i], SP_STRIDE, &stride));
        if (!p || stride != TILED_STRIDE || !MemMgr_IsMapped(p)) {
            printf("window buffer %d is no tiled video memory (%p, stride %d): stopping\n", i, (void*)p, stride);
            return 0;
        }
        w->luma[i] = p + offset[0];
        w->chroma[i] = p + offset[1];
        if (!i) printf("window buffers %dx%d, stride %d, chroma at +%d\n", bufW, bufH, stride, offset[1]);
        for (y = 0; y < bufH; ++y) memset(w->luma[i] + y * stride, 16, bufW);             // black
        for (y = 0; y < bufH / 2; ++y) memset(w->chroma[i] + y * stride, 128, bufW);
    }
    return 1;
}

static int windowPost(Window* w, int i, int bufW, int bufH) {
    int rect[4];
    rect[0] = rect[1] = 0; rect[2] = bufW; rect[3] = bufH;
    return screen_post_window(w->win, w->buf[i], 1, rect, 0) == 0;
}

// After the first post LayerManagerService makes the surface named by the window's id. Puts it above iDrive's 256,
// which stays visible underneath: if this program dies, iDrive is what remains.
static int windowShow(Window* w, int srcX, int srcY) {
    char cmd[768], text[64];
    int i, ok = 0;
    snprintf(cmd, sizeof(cmd), "get surface %d", w->surface);
    for (i = 0; i < 20 && !ok; ++i) {
        if (i) usleep(250000);
        ok = lmGet(cmd, "native surface:", text, sizeof(text)) && strcmp(text, "4294967295") && strcmp(text, "0");
    }
    if (!ok) { printf("LayerManager made no surface %d\n", w->surface); return 0; }
    w->shown = 1;
    snprintf(cmd, sizeof(cmd),
             LM "set surface %d source region %d %d %d %d; " LM "set surface %d destination region 0 0 %d %d; "
             LM "set surface %d opacity 1.0; " LM "set surface %d visibility 1; "
             LM "set layer " LM_LAYER " render order 0x%x,0x100",
             w->surface, srcX, srcY, PANEL_W, PANEL_H, w->surface, PANEL_W, PANEL_H, w->surface, w->surface, w->surface);
    system(cmd);
    snprintf(text, sizeof(text), "%d(0x%x), 256(0x100)", w->surface, w->surface);
    return lmOrderIs(text);
}
#endif
