// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// dce_bench: decodes an H.264 Annex B file with the head unit's hardware decoder and measures it
// (docs/how-it-works.md). With -x it also shows the top 1280x480 of each picture on the panel.
//
//   dce_bench FILE [-w 1280] [-h 720] [-f FPS] [-s SECONDS] [-d PICTURE -o OUT.nv12] [-x SURFACE]
//     -f  pace the pictures (0 = as fast as possible)      -s  loop the file for this long (0 = once)
//     -d  write this picture (counted from 1) to OUT.nv12
//     -x  LayerManager surface to show it on, an unused number such as 1282. It covers everything, the reversing camera
//         included: only with the car parked. Needs /opt/sys/lib in LD_LIBRARY_PATH for LayerManagerControl.
// Exit status: 0 all pictures decoded without an error, 1 errors, 2 could not start, 3 the decoder hung.
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "annexb.h"
#include "dce_abi.h"
#include "window.h"

enum { PADX = 32, PADY = 24, NBUF = 8 };   // the H.264 decoder writes a border around each picture

static volatile sig_atomic_t g_stop;
static void onStop(int sig) { (void)sig; g_stop = 1; }
static void onHang(int sig) {
    static const char m[] = "dce_bench: no answer from the decoder for 10 s, giving up\n";
    (void)sig;
    write(2, m, sizeof(m) - 1);
    _exit(3);
}

static double nowMs(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static void* pageAlloc(uint32_t len) {
    MemBlock b;
    memset(&b, 0, sizeof(b));
    b.pixelFormat = 4;
    b.len = len;
    return MemMgr_Alloc(&b, 1);
}
static void* argAlloc(int size) {
    void* p = dce_alloc(size);
    if (p) { memset(p, 0, size); *(int32_t*)p = size; }
    return p;
}

static uint8_t *g_mem[NBUF], *g_pic[NBUF], *g_uv[NBUF];
static int g_busy[NBUF];
static int g_width, g_height, g_pitch, g_rows;
static Window g_win;

static int dump(const char* path, const uint8_t* pic, const uint8_t* uv) {
    FILE* f = fopen(path, "wb");
    int y, ok = f != NULL;
    for (y = 0; ok && y < g_height; ++y)
        ok = fwrite(pic + (y + PADY) * g_pitch + PADX, 1, g_width, f) == (size_t)g_width;
    for (y = 0; ok && y < g_height / 2; ++y)
        ok = fwrite(uv + (y + PADY / 2) * g_pitch + PADX, 1, g_width, f) == (size_t)g_width;
    if (f && fclose(f)) ok = 0;
    printf("dump %s: %s\n", path, ok ? "ok" : strerror(errno));
    return ok;
}

int main(int argc, char** argv) {
    const char *file = NULL, *out = NULL;
    double fps = 0, seconds = 0, start, last, sumMs = 0, maxMs = 0, winMax = 0;
    unsigned long pictures = 0, shown = 0, errors = 0, late = 0, winPics = 0, dumpAt = 0;
    int i, rc = 2, fatal = 0, surface = 0, nbuf = NBUF, bufW, onScreen = -1, before = -1;
    double postSum = 0, postMax = 0;
    uint8_t *data = NULL, *input = NULL;
    size_t len = 0, pos = 0;
    uint32_t inputMax;
    int32_t err = 0;
    void *engine = NULL, *codec = NULL;
    DceParams* par = NULL; DceDynParams* dyn = NULL; DceStatus* st = NULL;
    DceBufDesc *ib = NULL, *ob = NULL; DceInArgs* ia = NULL; DceOutArgs* oa = NULL;
    FILE* f;

    g_width = 1280; g_height = 720;
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (i = 1; i < argc; ++i) {
        if (argv[i][0] != '-') { file = argv[i]; continue; }
        if (i + 1 >= argc) { file = NULL; break; }
        switch (argv[i][1]) {
            case 'w': g_width = atoi(argv[++i]); break;
            case 'h': g_height = atoi(argv[++i]); break;
            case 'f': fps = atof(argv[++i]); break;
            case 's': seconds = atof(argv[++i]); break;
            case 'd': dumpAt = strtoul(argv[++i], NULL, 10); break;
            case 'o': out = argv[++i]; break;
            case 'x': surface = atoi(argv[++i]); break;
            default: file = NULL; i = argc; break;
        }
    }
    if (!file || g_width < 64 || g_width > 1920 || g_height < 64 || g_height > 1088 ||
        (surface && (surface < 1282 || surface > 9999 || g_width < PANEL_W || g_height < PANEL_H))) {
        fprintf(stderr, "usage: dce_bench FILE [-w 1280] [-h 720] [-f FPS] [-s SECONDS] [-d PICTURE -o OUT.nv12] "
                        "[-x SURFACE]\n");
        return 2;
    }
    f = fopen(file, "rb");
    if (f) {
        long n;
        fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
        if (n > 0 && (data = malloc(n)) != NULL) len = fread(data, 1, n, f);
        fclose(f);
    }
    if (!len) { fprintf(stderr, "dce_bench: cannot read %s\n", file); return 2; }
    pos = annexb_start(data, len, 0);
    if (pos >= len) { fprintf(stderr, "dce_bench: %s is no Annex B stream\n", file); return 2; }
    if (pos) --pos;

    signal(SIGINT, onStop); signal(SIGTERM, onStop); signal(SIGHUP, onStop); signal(SIGALRM, onHang);
    {
        const int w = (g_width + 15) & ~15, h = (g_height + 15) & ~15;
        g_pitch = bufW = (w + 2 * PADX + 127) & ~127;
        g_rows = h + 4 * PADY;
        inputMax = w * h * 3 / 2;
        alarm(10);
        engine = Engine_open("ivahd_vidsvr", NULL, &err);
        if (!engine) { printf("Engine_open failed: %d\n", (int)err); goto done; }
        par = argAlloc(sizeof(*par)); dyn = argAlloc(sizeof(*dyn)); st = argAlloc(sizeof(*st));
        ib = argAlloc(sizeof(*ib)); ob = argAlloc(sizeof(*ob)); ia = argAlloc(sizeof(*ia)); oa = argAlloc(sizeof(*oa));
        input = pageAlloc(inputMax);
        if (!par || !dyn || !st || !ib || !ob || !ia || !oa || !input) { printf("out of decoder memory\n"); goto done; }
        if (surface) {
            nbuf = WIN_BUFS;
            alarm(30);
            if (!windowOpen(&g_win, surface, bufW, g_rows)) goto done;
            for (i = 0; i < nbuf; ++i) { g_pic[i] = g_win.luma[i]; g_uv[i] = g_win.chroma[i]; }
            g_pitch = TILED_STRIDE;
        } else {
            for (i = 0; i < nbuf; ++i) {
                if (!(g_mem[i] = pageAlloc(g_pitch * g_rows * 3 / 2))) { printf("picture buffer %d failed\n", i); goto done; }
                g_pic[i] = g_mem[i];
                g_uv[i] = g_mem[i] + g_pitch * g_rows;
            }
        }
        alarm(10);
        // BMW's values for H.264, with the low delay it also uses (displayDelay 0)
        par->maxWidth = w; par->maxHeight = h;
        par->maxFrameRate = 30000; par->maxBitRate = 10000000;
        par->dataEndianness = 1; par->forceChromaFormat = 9;          // bytes; NV12
        par->displayDelay = 0;
        par->inputDataMode = 3; par->outputDataMode = 3;              // whole pictures
        par->displayBufsMode = 1;
        par->metadataType[0] = par->metadataType[1] = par->metadataType[2] = -1;
        par->maxNumRefFrames = -1; par->errConcealmentMode = 1; par->temporalDirModePred = 1;
        par->presetLevelIdc = 12;
    }
    codec = VIDDEC3_create(engine, "ivahd_h264dec", par);
    if (!codec) { printf("VIDDEC3_create failed\n"); goto done; }
    dyn->newFrameFlag = 1;
    err = VIDDEC3_control(codec, XDM_SETPARAMS, dyn, st);
    if (err) { printf("VIDDEC3_control failed: %d, extended 0x%08x\n", (int)err, (unsigned)st->extendedError); goto done; }
    printf("decoder ready: %dx%d, pitch %d, rows %d, %d buffers\n", g_width, g_height, g_pitch, g_rows, nbuf);
    if (surface) {
        alarm(60);
        if (!windowPost(&g_win, 0, bufW, g_rows)) { printf("screen_post_window: %s\n", strerror(errno)); goto done; }
        onScreen = 0;
        if (!windowShow(&g_win, PADX, PADY)) goto done;
        printf("on the panel as surface %d\n", surface);
    }

    rc = 0;
    start = last = nowMs();
    while (!g_stop && !fatal) {
        size_t n = pos < len ? annexb_next_au(data, len, pos) : 0;
        double t, d;
        int b;
        if (!n) {
            if (nowMs() - start >= seconds * 1000) break;
            pos = annexb_start(data, len, 0);
            if (pos) --pos;
            continue;
        }
        if (seconds > 0 && nowMs() - start >= seconds * 1000) break;
        if (n > inputMax) { printf("picture %lu too large (%lu bytes)\n", pictures + 1, (unsigned long)n); ++errors; break; }
        // neither held by the decoder nor on the panel (the last picture posted, and the one before it until vsync)
        for (b = 0; b < nbuf && (g_busy[b] || b == onScreen || b == before); ++b) {}
        if (b == nbuf) { printf("picture %lu: no free buffer\n", pictures + 1); ++errors; break; }
        if (fps > 0) {
            const double wait = start + pictures * 1000.0 / fps - nowMs();
            if (wait > 0) usleep((unsigned)(wait * 1000));
            else if (wait < -1000.0 / fps) ++late;
        }
        memcpy(input, data + pos, n);
        pos += n;
        ib->numBufs = 1;
        ib->descs[0].buf = TilerMem_VirtToPhys(input);
        ib->descs[0].bytes = n;
        ob->numBufs = 2;
        ob->descs[0].buf = TilerMem_VirtToPhys(g_pic[b]);
        ob->descs[1].buf = TilerMem_VirtToPhys(g_uv[b]);
        if (surface) {   // tiled 8 and 16 bit memory, given as width and height
            ob->descs[0].memType = 1; ob->descs[0].bytes = TILED_STRIDE; ob->descs[0].unused = g_rows;
            ob->descs[1].memType = 2; ob->descs[1].bytes = TILED_STRIDE / 2; ob->descs[1].unused = g_rows / 2;
        } else {
            ob->descs[0].bytes = g_pitch * g_rows;
            ob->descs[1].bytes = g_pitch * g_rows / 2;
        }
        ia->numBytes = n;
        ia->inputID = b + 1;
        g_busy[b] = 1;
        __asm__ __volatile__("dsb" : : : "memory");   // uncached memory: only the write buffer has to drain
        alarm(10);
        t = nowMs();
        err = VIDDEC3_process(codec, ib, ob, ia, oa);
        d = nowMs() - t;
        ++pictures; ++winPics;
        sumMs += d;
        if (d > maxMs) maxMs = d;
        if (d > winMax) winMax = d;
        if (err || oa->extendedError) {
            if (++errors <= 20)
                printf("picture %lu: result %d, extended 0x%08x, %d of %lu bytes used\n", pictures, (int)err,
                       (unsigned)oa->extendedError, (int)oa->bytesConsumed, (unsigned long)n);
            if (err && XDM_IS_FATAL(oa->extendedError)) fatal = 1;
        }
        for (i = 0; i < 20 && oa->outputID[i]; ++i) {
            const int id = oa->outputID[i] - 1;
            if (id < 0 || id >= nbuf) continue;
            if (++shown == 1) {
                int k;
                printf("first picture after %.1f ms; displayBufs", nowMs() - start);
                for (k = 0; k < 63; ++k) printf(" %x", (unsigned)oa->displayBufs[k]);
                printf("\n");
            }
            if (surface) {
                const double p = nowMs();
                double ms;
                if (!windowPost(&g_win, id, bufW, g_rows)) {
                    printf("screen_post_window: %s\n", strerror(errno));
                    ++errors;
                    fatal = 1;
                }
                ms = nowMs() - p;
                postSum += ms;
                if (ms > postMax) postMax = ms;
                before = onScreen;
                onScreen = id;
            }
            if (out && shown == dumpAt) dump(out, g_pic[id], g_uv[id]);
        }
        for (i = 0; i < 20 && oa->freeBufID[i]; ++i) {
            const int id = oa->freeBufID[i] - 1;
            if (id >= 0 && id < nbuf) g_busy[id] = 0;
        }
        t = nowMs();
        if (t - last >= 5000) {
            printf("%6.0f s: %lu pictures, %.1f/s, longest %.1f ms, errors %lu\n", (t - start) / 1000, pictures,
                   winPics * 1000.0 / (t - last), winMax, errors);
            last = t; winPics = 0; winMax = 0;
        }
    }
    {
        const double total = nowMs() - start;
        printf("result: %lu pictures in %.1f s (%.1f/s), %lu shown, decode %.2f ms average / %.1f ms longest, %lu late, "
               "%lu errors%s\n", pictures, total / 1000, total > 0 ? pictures * 1000.0 / total : 0.0, shown,
               pictures ? sumMs / pictures : 0.0, maxMs, late, errors, fatal ? ", FATAL" : "");
        if (surface) printf("post %.2f ms average / %.1f ms longest\n", shown ? postSum / shown : 0.0, postMax);
        if (errors || fatal || !shown) rc = 1;
    }
    alarm(30);
    windowHide(&g_win);
    // Drain as BMW does: flush, then empty calls until the decoder reports an error.
    alarm(10);
    if (VIDDEC3_control(codec, XDM_FLUSH, dyn, st) == 0) {
        for (i = 0; i < 20; ++i) {
            ib->numBufs = ob->numBufs = 0;
            ia->numBytes = ia->inputID = 0;
            if (VIDDEC3_process(codec, ib, ob, ia, oa)) break;
        }
    }
done:
    alarm(30);
    windowHide(&g_win);
    if (codec) VIDDEC3_delete(codec);
    windowClose(&g_win);
    for (i = 0; i < NBUF; ++i) if (g_mem[i]) MemMgr_Free(g_mem[i]);
    if (input) MemMgr_Free(input);
    if (par) dce_free(par);
    if (dyn) dce_free(dyn);
    if (st) dce_free(st);
    if (ib) dce_free(ib);
    if (ob) dce_free(ob);
    if (ia) dce_free(ia);
    if (oa) dce_free(oa);
    if (engine) Engine_close(engine);
    free(data);
    printf("decoder closed, status %d\n", rc);
    return rc;
}
