/* nbt_carplay: the car's position for the iPhone: the file, the switch, the log (cp_location.c has the rest).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * nbt-aad writes what the car says about itself to CAR_FILE (car/car_file.hpp): position, speed and gear, the same that
 * Android Auto gets. Off with NBT_CAR_GPS=0 (the file "settings"), and while the head unit's clock is not set, because the
 * sentences carry the time. This car gives no wheel counters and no yaw rate, so there is no dead reckoning: in a tunnel the
 * last position goes out marked not valid, and the iPhone goes on by itself. Never a position in the log.
 */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cp.h"

#ifndef CAR_FILE
#define CAR_FILE "/dev/shmem/nbt-aad-car"
#endif

enum { POLL_MS = 200, FIRST_MS = 15000, LOG_MS = 300000 };

static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;   /* the link's thread and watch() */
static struct loc g_loc;
static int g_on;
static long long g_polled, g_log_at;
static enum loc_state g_said;
static int g_said_heading = LOC_H_256;

static int clock_set(void)
{
    return time(0) >= 1704067200;
}

int location_enabled(void)
{
    static int said;
    if (g_on && !clock_set() && !said++)
        say("location: the head unit's clock is not set: the car's GPS is not offered to the iPhone yet");
    return g_on && clock_set();
}

void location_start(void)
{
    const char* v = getenv("NBT_CAR_GPS");
    if (g_on || (v && !strcmp(v, "0")))
        return;
    pthread_mutex_lock(&g_mx);
    loc_init(&g_loc);
    g_loc.win_at = ms_now();
    g_log_at = ms_now() + FIRST_MS;
    g_on = 1;
    pthread_mutex_unlock(&g_mx);
    say("location: the car's GPS for the iPhone is on");
}

/* The file's times are CLOCK_MONOTONIC's ms in 32 bits. */
static long long car_time(long long now, unsigned at)
{
    const int ago = (int)((unsigned)now - at);
    return ago > 0 ? now - ago : now;
}

/* The course in the file is a right one: turned back into the car's own number, which loc_gps() checks against the way driven. */
static void car_file(long long now)
{
    const char* const e = getenv("NBT_CAR_SPEED");   /* the file is there for both phones, whatever Android Auto gets */
    const int speeds = !e || strcmp(e, "0");
    static unsigned fix_seen;
    static int gear_seen = -1;
    char b[600], r[160], *line, *next;
    int v, gear, lat, lon, speed, course;
    unsigned at, acc;
    struct loc_fix f;
    const int got = file_read(CAR_FILE, b, sizeof(b) - 1);
    if (got <= 0)
        return;
    b[got] = 0;
    for (line = b; line && *line; line = next) {
        if ((next = strchr(line, '\n')) != 0)
            *next++ = 0;
        if (!speeds && (!strncmp(line, "speed ", 6) || !strncmp(line, "gear ", 5)))
            continue;
        if (sscanf(line, "speed %d %u", &v, &at) == 2) {
            const long long t = car_time(now, at);
            const int n = snprintf(r, sizeof(r), "s %lld %d\n", t, v < 0 ? -v : v);
            if (v)
                snprintf(r + n, sizeof(r) - (unsigned)n, "d %lld %d\n", t, v < 0 ? 2 : 1);
            loc_records(&g_loc, r);
        } else if (sscanf(line, "gear %d", &gear) == 1 && gear != gear_seen) {
            gear_seen = gear;
            snprintf(r, sizeof(r), "g %lld %c\n", now, gear == 0 ? 'N' : gear == 100 ? 'D' : gear == 101 ? 'P' : gear == 102 ? 'R' : '?');
            loc_records(&g_loc, r);
        } else if (sscanf(line, "fix %d %d %u %u %d %d", &lat, &lon, &acc, &at, &speed, &course) == 6 && at != fix_seen) {
            fix_seen = at;
            memset(&f, 0, sizeof(f));
            f.lat_e7 = lat;
            f.lon_e7 = lon;
            f.speed = speed < 0 ? -1 : speed / 1000.0;
            f.course = course < 0 ? -1 : fmod(360.0 - fmod(360.0 - course / 1e6, 360.0) / 1.40625, 360.0);
            loc_gps(&g_loc, car_time(now, at), &f);
        }
    }
}

static void report(long long now)
{
    char b[1600], *p, *e;
    loc_report(&g_loc, b, sizeof(b), now);
    for (p = b; (e = strchr(p, '\n')) != 0; p = e + 1)
        say("location: %.*s", (int)(e - p), p);
    g_log_at = now + LOG_MS;
}

static void poll_locked(long long now)
{
    static const char* const text[] = {
        "no position yet",
        "the car's position is valid",
        "no new position, the car hardly moved: the last one stays valid",
        "no new position from the GPS: the last valid one goes out once a second, marked not valid",
    };
    if (now - g_polled < POLL_MS)
        return;
    g_polled = now;
    car_file(now);
    loc_update(&g_loc, now);
    if (g_loc.state != g_said && !(g_loc.state == LOC_FIX && g_said == LOC_HELD) &&
        !(g_loc.state == LOC_HELD && g_said == LOC_FIX)) {   /* at every red light: not worth a line */
        g_said = g_loc.state;
        say("location: %s", text[g_said]);
    }
    if (g_loc.heading != g_said_heading) {
        g_said_heading = g_loc.heading;
        say("location: the car's heading counts another way than taken before");
    }
}

int location_offers(void)
{
    const long long now = ms_now();
    int r = 0;
    if (!g_on)
        return 0;
    pthread_mutex_lock(&g_mx);
    g_polled = 0;
    poll_locked(now);
    if (loc_has_speed(&g_loc, now))
        r = LOC_PASCD;
    pthread_mutex_unlock(&g_mx);
    return r;
}

void location_request(struct loc_link* k, unsigned kinds)
{
    if (!g_on)
        return;
    pthread_mutex_lock(&g_mx);
    loc_start(&g_loc, k, kinds, ms_now());
    pthread_mutex_unlock(&g_mx);
}

int location_wait(const struct loc_link* k, int max_ms)
{
    int w;
    if (!g_on || !k->on)
        return max_ms;
    pthread_mutex_lock(&g_mx);
    w = loc_wait(k, ms_now());
    pthread_mutex_unlock(&g_mx);
    return w < 0 || w > max_ms ? max_ms : w < 10 ? 10 : w;
}

unsigned location_due(struct loc_link* k, char out[LOC_MAX][LOC_SENTENCE])
{
    static const char* const names[] = {"GGA", "RMC", "PASCD"};
    unsigned kind[LOC_MAX], n, i;
    struct timespec t;
    long long now;
    if (!g_on || !k->on)
        return 0;
    pthread_mutex_lock(&g_mx);
    now = ms_now();
    poll_locked(now);
    clock_gettime(CLOCK_REALTIME, &t);
    n = loc_due(&g_loc, k, now, (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000, out, kind);
    for (i = 0; i < n; ++i) {
        const unsigned j = kind[i] == LOC_GGA ? 0 : kind[i] == LOC_RMC ? 1 : 2;
        if (k->sent[j] == 1)
            say("iap2: location: the first %s goes to the iPhone", names[j]);
    }
    if (now >= g_log_at)
        report(now);
    pthread_mutex_unlock(&g_mx);
    return n;
}
