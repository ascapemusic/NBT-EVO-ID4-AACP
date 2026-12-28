// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef SCREEN_VIDEO_H
#define SCREEN_VIDEO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The part of QNX's Screen library (libscreen.so on the head unit) that nbt-aad uses. */

typedef void* screen_context_t;
typedef void* screen_window_t;
typedef void* screen_buffer_t;
typedef void* screen_display_t;
typedef void* screen_pixmap_t;

#define SCREEN_APPLICATION_CONTEXT 0
#define SCREEN_APPLICATION_WINDOW  0
/* The display-manager context (per-display access, what the daemon's OSD/video path and --screenshot use). */
#define SCREEN_DISPLAY_MANAGER_CONTEXT (1 << 3)

#define SCREEN_PROPERTY_DISPLAY        11
#define SCREEN_PROPERTY_FORMAT         14
#define SCREEN_PROPERTY_ID_STRING      20
#define SCREEN_PROPERTY_POINTER        34
#define SCREEN_PROPERTY_POSITION       35
#define SCREEN_PROPERTY_RENDER_BUFFERS 37
#define SCREEN_PROPERTY_SOURCE_SIZE    40
/* A display's size too, two ints. */
#define SCREEN_PROPERTY_SIZE           40
/* The size of a buffer object, two ints: what a pixmap is created with. Windows use 40. */
#define SCREEN_PROPERTY_BUFFER_PIXELS  5
#define SCREEN_PROPERTY_USAGE          48
/* Checked on the unit: screen_get_buffer_property_iv returns exactly width * 4 for it. */
#define SCREEN_PROPERTY_STRIDE         44
#define SCREEN_PROPERTY_DISPLAY_COUNT  59
#define SCREEN_PROPERTY_DISPLAYS       60

#define SCREEN_FORMAT_RGBA8888 8
#define SCREEN_FORMAT_RGBX8888 9
/* Usage bits. The windows set bit 0 and bit 2; the pixmap of --screenshot asks for the native format, bit 3. */
#define SCREEN_USAGE_NATIVE    (1 << 0)
#define SCREEN_USAGE_READ      (1 << 1)
#define SCREEN_USAGE_WRITE     (1 << 2)
#define SCREEN_USAGE_HW_NATIVE (1 << 3)

/* QNX Screen API Functions exported by libscreen.so */
int screen_create_context(screen_context_t *ctx, int flags);
int screen_destroy_context(screen_context_t ctx);
int screen_create_window_type(screen_window_t *win, screen_context_t ctx, int type);
int screen_destroy_window(screen_window_t win);
int screen_create_window_group(screen_window_t win, const char *name);
int screen_create_window_buffers(screen_window_t win, int count);
int screen_get_context_property_iv(screen_context_t ctx, int prop, int *val);
int screen_get_context_property_pv(screen_context_t ctx, int prop, void **val);
int screen_set_window_property_iv(screen_window_t win, int prop, const int *val);
int screen_set_window_property_cv(screen_window_t win, int prop, int len, const char *val);
int screen_set_window_property_pv(screen_window_t win, int prop, void **val);
int screen_get_window_property_pv(screen_window_t win, int prop, void **val);
int screen_get_window_property_iv(screen_window_t win, int prop, int *val);
int screen_get_buffer_property_pv(screen_buffer_t buf, int prop, void **val);
int screen_get_buffer_property_iv(screen_buffer_t buf, int prop, int *val);
/* Reading the display (--screenshot). */
int screen_get_display_property_iv(screen_display_t disp, int prop, int *val);
int screen_create_pixmap(screen_pixmap_t *pix, screen_context_t ctx);
int screen_destroy_pixmap(screen_pixmap_t pix);
int screen_set_pixmap_property_iv(screen_pixmap_t pix, int prop, const int *val);
int screen_create_pixmap_buffer(screen_pixmap_t pix);
int screen_get_pixmap_property_pv(screen_pixmap_t pix, int prop, void **val);
int screen_read_display(screen_display_t disp, screen_buffer_t buf, int count, const int *rects, int flags);
int screen_fill(screen_context_t ctx, screen_buffer_t buf, const int *attribs);
int screen_post_window(screen_window_t win, screen_buffer_t buf, int count, const int *rects, int flags);
int screen_get_window_property_cv(screen_window_t win, int prop, int len, char *val);
#ifdef __cplusplus
}
#endif

#endif /* SCREEN_VIDEO_H */
