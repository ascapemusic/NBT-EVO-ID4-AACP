/* SPDX-License-Identifier: GPL-3.0-only */
/* frame_pace.h: when a picture of the phone goes on to the decoder, so that pictures that came unevenly are shown evenly.
 *
 * The decoder shows a picture as soon as it gets it. Over Wi-Fi one comes late, the next ones close behind it: a jerk.
 * Every picture carries the phone's own time (pts, microseconds). The quickest way here of the last 5 to 10 s (the
 * smallest arrival - pts) is the base; a picture is due at pts + base + delay. The delay follows how late pictures really
 * come (98 of 100 are in time), never more than the limit: next to nothing over a cable, more over a poor link.
 * A picture that is later than that goes on at once; none is dropped here, the order stays. pts 0 (none): at once.
 * A pts in another unit does no harm: the pictures are then all held for the same time, or not at all.
 * All times in microseconds on one clock (arrival, due); limit 0 = off, still measured. No locks: the caller has one.
 */
#ifndef NBT_FRAME_PACE_H
#define NBT_FRAME_PACE_H

#include <string.h>

enum { PACE_BINS = 100, PACE_BUCKET_US = 5000000, PACE_UNEVEN_US = 16000, PACE_GAP_US = 50000 };

struct pace_bucket {
    long long base;                 /* smallest arrival - pts */
    unsigned n, late[PACE_BINS + 1]; /* pictures; how many came 0, 1, 2 ... ms after the base */
};

struct frame_pace {
    struct pace_bucket now, before;
    long long bucket_at, last_pts;
    long limit, delay;
    /* for the log, since the last pace_report() */
    unsigned pictures, phone_gaps, uneven_in, uneven_out;
    long long in_pts, in_at, out_pts, out_at, held;
};

static inline void pace_start(struct frame_pace* p, long limit_us)
{
    memset(p, 0, sizeof(*p));
    p->limit = limit_us;
}

/* the wanted delay: 98 of 100 pictures of both buckets are in time */
static inline long pace_wanted(const struct frame_pace* p)
{
    const unsigned n = p->now.n + p->before.n;
    unsigned seen = 0;
    long ms = 0;
    if (n < 30)
        return 0;
    for (; ms < PACE_BINS; ++ms) {
        seen += p->now.late[ms] + p->before.late[ms];
        if (seen * 100ULL >= n * 98ULL)
            break;
    }
    ms = ms * 1000 + 1000;          /* the upper end of its millisecond */
    return ms < p->limit ? ms : p->limit;
}

/* a picture came: when it is due, 0 = at once */
static inline long long pace_due(struct frame_pace* p, long long pts, long long arrival)
{
    long long way, base, late, due;
    long wanted;
    if (pts <= 0)
        return 0;
    if (p->in_pts && pts >= p->in_pts) {
        const long long step = pts - p->in_pts, off = arrival - p->in_at - step;
        p->phone_gaps += step > PACE_GAP_US;
        p->uneven_in += off > PACE_UNEVEN_US || off < -PACE_UNEVEN_US;
    }
    ++p->pictures;
    p->in_pts = pts;
    p->in_at = arrival;
    if (pts < p->last_pts) {        /* the phone's clock started again */
        memset(&p->now, 0, sizeof(p->now));
        memset(&p->before, 0, sizeof(p->before));
    }
    p->last_pts = pts;
    if (p->now.n && arrival - p->bucket_at >= PACE_BUCKET_US) {
        p->before = p->now;
        memset(&p->now, 0, sizeof(p->now));
    }
    if (!p->now.n)
        p->bucket_at = arrival;
    way = arrival - pts;
    if (!p->now.n || way < p->now.base)
        p->now.base = way;
    base = p->before.n && p->before.base < p->now.base ? p->before.base : p->now.base;
    late = (way - base) / 1000;
    ++p->now.n;
    ++p->now.late[late < PACE_BINS ? late : (long long)PACE_BINS];
    if (!p->limit) {
        p->delay = 0;
        return 0;
    }
    wanted = pace_wanted(p);        /* longer by 1 ms a picture, shorter by 0.2 ms: no jump of its own */
    if (p->delay < wanted)
        p->delay = wanted - p->delay > 1000 ? p->delay + 1000 : wanted;
    else
        p->delay = p->delay - wanted > 200 ? p->delay - 200 : wanted;
    due = pts + base + p->delay;
    return due > arrival ? due : 0;
}

/* a picture has gone on to the decoder */
static inline void pace_out(struct frame_pace* p, long long pts, long long arrival, long long now)
{
    if (pts <= 0)
        return;
    if (p->out_pts && pts >= p->out_pts) {
        const long long off = now - p->out_at - (pts - p->out_pts);
        p->uneven_out += off > PACE_UNEVEN_US || off < -PACE_UNEVEN_US;
    }
    p->out_pts = pts;
    p->out_at = now;
    p->held += now - arrival;
}

/* a new count for the log */
static inline void pace_report(struct frame_pace* p)
{
    p->pictures = p->phone_gaps = p->uneven_in = p->uneven_out = 0;
    p->held = 0;
}

#endif
