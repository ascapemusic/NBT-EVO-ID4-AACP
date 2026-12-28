/* BACK with nothing to go back to -> the phone's home screen (2026-12-16).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * The car sends BACK to the phone, and has done so all along (our logs: every press of the driver's goes out, down and
 * up). Android Auto and CarPlay use it to go back inside an app; on an app's first page they ignore it, which looks like
 * a dead button. So after a BACK the phone's picture is watched: when it has not changed by BACK_HOME_MS after the
 * release, the phone's home screen is asked for, as the back key of an Android phone does on an app's first page.
 *
 * "Changed" is counted in the H.264 stream, without decoding it: bytes of the frames that are not key frames (those come
 * on request too, with a still screen behind them), less BACK_HOME_IDLE a frame (a still screen may send tiny ones, and a
 * progress bar). A moving map changes all the time, so there BACK stays what the phone makes of it. Every other key or
 * turn in between ends the watch. NBT_BACK_HOME=0 in the file "settings" switches this off (iDrive 4).
 * The limits are estimates, not measured in a car yet: both programs log the count of every BACK.
 *
 * Used by nbt-carplay (cp_input.c, cp_screen.c) and nbt-aad (main.cpp); C89-ish for both compilers.
 */
#ifndef NBT_BACK_HOME_H
#define NBT_BACK_HOME_H

#include <stdlib.h>
#define BACK_HOME_MS 800        /* after the release: time for the phone to show the page before */
#define BACK_HOME_HELD_MS 1500  /* held longer than this: not a press */
#define BACK_HOME_IDLE 600      /* bytes of a frame that count for nothing */
#define BACK_HOME_SAME 3000     /* less than this since the press: the picture is the same */

struct back_home {
    int state;                  /* 0 nothing, 1 BACK is held, 2 released: waiting */
    long long at;               /* of the last change of state, ms */
    unsigned from;              /* the picture's counter at the press */
};

static inline int back_home_off(void)
{
    const char* v = getenv("NBT_BACK_HOME");
    return v && v[0] == '0';
}

/* what one video frame adds to the picture's counter */
static inline unsigned back_home_frame(unsigned bytes, int key_frame)
{
    return key_frame || bytes <= BACK_HOME_IDLE ? 0u : bytes - BACK_HOME_IDLE;
}

static inline void back_home_key(struct back_home* b, int down, long long now, unsigned counter)
{
    if (down) {
        b->state = 1;
        b->at = now;
        b->from = counter;
    } else if (b->state == 1) {
        b->state = now - b->at <= BACK_HOME_HELD_MS ? 2 : 0;
        b->at = now;
    }
}

static inline void back_home_other(struct back_home* b)
{
    b->state = 0;
}

/* called often: 0 not yet / nothing to do, 1 the picture changed, 2 it did not (the caller asks for the home screen);
 * *changed = the count, for the log */
static inline int back_home_due(struct back_home* b, long long now, unsigned counter, unsigned* changed)
{
    if (b->state != 2 || now - b->at < BACK_HOME_MS)
        return 0;
    b->state = 0;
    *changed = counter - b->from;
    return *changed >= BACK_HOME_SAME ? 1 : 2;
}

#endif
