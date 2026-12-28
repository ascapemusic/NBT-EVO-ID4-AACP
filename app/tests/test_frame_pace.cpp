/* SPDX-License-Identifier: GPL-3.0-only */
/* Host test for src/video/frame_pace.h with made-up links. */
#include <stdio.h>
#include <stdlib.h>
#include "../src/video/frame_pace.h"

static int g_bad, g_n;
static void check(int ok, const char* what)
{
    ++g_n;
    if (!ok) {
        ++g_bad;
        printf("FAIL %s\n", what);
    }
}

static unsigned g_seed;
static long rnd(long below) { g_seed = g_seed * 1103515245u + 12345u; return (long)((long long)(g_seed / 65536 % 32768) * below / 32768); }

enum { STEADY, WIFI, BURSTS, POOR };
/* how long picture i needs to get here */
static long way(int link, int i)
{
    switch (link) {
    case STEADY: return 3000 + rnd(800);
    case WIFI: return 3000 + rnd(4000) + (rnd(100) < 12 ? 10000 + rnd(30000) : 0);
    case BURSTS: return 3000 + rnd(2000) + (i % 90 < 6 ? (6 - i % 90) * 33000 : 0);   /* 200 ms nothing, then all */
    default: return 3000 + rnd(120000);
    }
}

struct result { long max_hold; unsigned in, out, n; long delay; int order; };
/* n pictures 33 ms apart over a link; counted from the 300th on */
static struct result run(struct frame_pace* p, int link, int n, long long pts, long long at0)
{
    struct result r = {0, 0, 0, 0, 0, 1};
    long long arrival = 0, out = 0;
    g_seed = 1;
    for (int i = 0; i < n; ++i, pts += 33333) {
        long long a = at0 + (long long)i * 33333 + way(link, i), due, o;
        if (a < arrival)
            a = arrival;   /* TCP: in order */
        arrival = a;
        due = pace_due(p, pts, a);
        o = due > a ? due : a;
        if (o < out)
            o = out;
        r.order &= o >= a;
        out = o;
        if (o - a > r.max_hold)
            r.max_hold = (long)(o - a);
        pace_out(p, pts, a, o);
        if (i == 300)
            pace_report(p);
    }
    r.in = p->uneven_in; r.out = p->uneven_out; r.n = p->pictures; r.delay = p->delay;
    return r;
}

int main(void)
{
    static const char* const name[] = {"steady", "wifi", "bursts", "poor"};
    struct frame_pace p;
    struct result r[4];
    for (int l = 0; l < 4; ++l) {
        pace_start(&p, 60000);
        r[l] = run(&p, l, 3000, 5000000000LL, 77000000LL);
        printf("%-7s pictures %u uneven in %u out %u, delay %ld us, longest hold %ld us\n", name[l], r[l].n, r[l].in, r[l].out,
               r[l].delay, r[l].max_hold);
        check(r[l].order && r[l].max_hold <= 61000, "never before it came, never held longer than the limit");
    }
    check(r[STEADY].delay <= 2000 && !r[STEADY].out, "a steady link is not delayed");
    check(r[WIFI].in > 200 && r[WIFI].out * 5 < r[WIFI].in, "Wi-Fi: at least five times fewer uneven steps");
    check(r[BURSTS].out <= r[BURSTS].in, "bursts longer than the limit: not worse");
    check(r[POOR].out < r[POOR].in, "a poor link: better");

    pace_start(&p, 0);
    struct result off = run(&p, WIFI, 3000, 5000000000LL, 77000000LL);
    check(off.max_hold == 0 && off.delay == 0 && off.in == off.out && off.in > 200, "off: nothing held, still measured");
    p.limit = 60000;
    check(pace_due(&p, 0, 1) == 0, "no time stamp: at once");

    /* the phone's clock starts again (new session): held no longer than the limit, and smooth again */
    pace_start(&p, 60000);
    run(&p, WIFI, 1000, 5000000000LL, 77000000LL);
    struct result again = run(&p, WIFI, 2000, 1000, 900000000LL);
    check(again.max_hold <= 61000 && again.out * 5 < again.in, "the phone's clock starts again");

    /* the phone's clock jumps ahead by a minute: at most two buckets later everything is in time again */
    pace_start(&p, 60000);
    run(&p, STEADY, 1000, 5000000000LL, 77000000LL);
    struct result ahead = run(&p, STEADY, 1000, 5000000000LL + 33333LL * 1000 + 60000000LL, 77000000LL + 33333LL * 1000);
    check(ahead.max_hold <= 61000, "the phone's clock jumps ahead");
    struct result back = run(&p, STEADY, 1000, 5000000000LL + 33333LL * 2000 + 60000000LL, 77000000LL + 33333LL * 2000 + 30000000LL);
    check(back.max_hold <= 61000, "a pause of the link");

    /* milliseconds or nanoseconds instead of microseconds */
    for (int k = 0; k < 2; ++k) {
        long long most = 0;
        pace_start(&p, 60000);
        for (long long i = 0; i < 900; ++i) {
            const long long a = 1000000 + i * 33333, d = pace_due(&p, k ? (i + 1) * 33333000 : (i + 1) * 33, a);
            if (d && d - a > most)
                most = d - a;
        }
        check(most <= 61000, "a time stamp in another unit does not hold the picture");
    }
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
