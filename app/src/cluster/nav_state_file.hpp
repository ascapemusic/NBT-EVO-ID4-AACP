// SPDX-License-Identifier: GPL-3.0-only
// Android Auto's navigation channel (ch 10) -> /dev/shmem/nbt-aad-nav.state, read by id4_cluster.cpp. The decoding is the
// NBT Android Auto / CarPlay project's (aa_video_capture.cpp).
//   0x8003 NavigationStatus          {1 status: 1 active, 2 inactive, 3 rerouting}
//   0x8006 NavigationState           {1 steps[] {1 maneuver {1 type, 2 exit_number, 3 exit_angle}, 2 road {1 name},
//                                                3 lanes[] {1 directions[] {1 shape, 2 highlighted}}}}
//   0x8007 NavigationCurrentPosition {1 step_distance {1 distance {1 meters, 2 display_value, 3 display_units}},
//                                     2 destination_distances[] {1 distance, 2 arrival time as text, 3 seconds}}
//   older phones: 0x8004 NextTurnEvent {1 road, 2 turn_side, 3 event, 6 exit_angle}, 0x8005 NextTurnDistanceEvent
//   {1 distance_m, 3 display_distance_e3, 4 unit}
#ifndef CLUSTER_NAV_STATE_FILE_HPP
#define CLUSTER_NAV_STATE_FILE_HPP
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
namespace nbt {
namespace navfile {
inline const char* file() {
    const char* f = getenv("NBT_NAV_STATE");   // aa.sh sets it; not set = nothing is written
    return f && *f ? f : "";
}
enum NavMessage {
    kNavStatus = 0x8003,
    kNextTurnEvent = 0x8004,         // old phones
    kNextTurnDistanceEvent = 0x8005, // old phones
    kNavState = 0x8006,
    kNavCurrentPosition = 0x8007
};

struct NavInfo {
    int status;         // 1 active, 2 inactive, 3 rerouting (0 = nothing received yet)
    int type;           // maneuver type of the next step
    int unit;           // display unit of dist_text (1 m, 2/3 km, 4/5 mi, 6 ft, 7 yd)
    int type2;          // maneuver type of the step after (-1 = none)
    long long dist_m;   // distance to the next maneuver in metres (-1 = unknown)
    long long exit_angle;
    int exit_number;    // roundabout exit number (0 = none/unknown)
    bool has_angle;
    std::string road, dist_text, road2, lanes; // lanes: "4h,1o,1o" (see nav_status)
    long long dest_m, eta_s; // metres / seconds to the destination (-1 = unknown)
    long long dest_at;       // CLOCK_MONOTONIC in ms of the message that gave eta_s (0 = none): the cluster ages the seconds
    unsigned seq;       // incremented on every write
    // type -1: a route that has not named a turn yet draws no arrow (0 would be straight on)
    NavInfo() : status(0), type(-1), unit(0), type2(-1), dist_m(-1), exit_angle(0), exit_number(0), has_angle(false),
                dest_m(-1), eta_s(-1), dest_at(0), seq(0) {}
};
static NavInfo g_nav;

// ---- minimal protobuf reader (no generated code on the head unit) ----

// one varint at p (advances p); false if it runs past e
inline bool pb_varint(const uint8_t*& p, const uint8_t* e, unsigned long long& v)
{
    v = 0;
    for (int sh = 0; p < e && sh < 64; sh += 7) {
        uint8_t b = *p++;
        v |= (unsigned long long)(b & 0x7f) << sh;
        if (!(b & 0x80))
            return true;
    }
    return false;
}

// First occurrence of field num in a message: varint -> *v, length-delimited -> *d / *n.
// Returns the wire type (0 or 2) or -1 if the field is missing or the message is malformed.
inline int pb_field(const uint8_t* p, size_t len, unsigned num, unsigned long long* v, const uint8_t** d, size_t* n)
{
    const uint8_t* e = p + len;
    while (p < e) {
        unsigned long long tag, x;
        if (!pb_varint(p, e, tag))
            return -1;
        unsigned w = (unsigned)(tag & 7), f = (unsigned)(tag >> 3); // wire type, field number
        if (w == 0) { // varint
            if (!pb_varint(p, e, x))
                return -1;
            if (f == num) {
                if (v)
                    *v = x;
                return 0;
            }
        } else if (w == 2) { // length-delimited
            if (!pb_varint(p, e, x) || x > (unsigned long long)(e - p))
                return -1;
            if (f == num) {
                if (d)
                    *d = p;
                if (n)
                    *n = (size_t)x;
                return 2;
            }
            p += x;
        } else if (w == 1) { // 64 bit
            if (e - p < 8)
                return -1;
            p += 8;
        } else if (w == 5) { // 32 bit
            if (e - p < 4)
                return -1;
            p += 4;
        } else
            return -1;
    }
    return -1;
}

// sub-message (or bytes) field num
inline bool pb_sub(const uint8_t* p, size_t len, unsigned num, const uint8_t** d, size_t* n)
{
    return pb_field(p, len, num, 0, d, n) == 2;
}

// k-th (0-based) length-delimited occurrence of field num (repeated sub-messages such as NavigationState.steps)
inline bool pb_sub_nth(const uint8_t* p, size_t len, unsigned num, unsigned k, const uint8_t** d, size_t* n)
{
    const uint8_t* e = p + len;
    while (p < e) {
        unsigned long long tag, x;
        if (!pb_varint(p, e, tag))
            return false;
        unsigned w = (unsigned)(tag & 7), f = (unsigned)(tag >> 3);
        if (w == 0) {
            if (!pb_varint(p, e, x))
                return false;
        } else if (w == 2) {
            if (!pb_varint(p, e, x) || x > (unsigned long long)(e - p))
                return false;
            if (f == num) {
                if (!k) {
                    *d = p;
                    *n = (size_t)x;
                    return true;
                }
                --k;
            }
            p += x;
        } else if (w == 1) {
            if (e - p < 8)
                return false;
            p += 8;
        } else if (w == 5) {
            if (e - p < 4)
                return false;
            p += 4;
        } else
            return false;
    }
    return false;
}

// integer field num
inline bool pb_int(const uint8_t* p, size_t len, unsigned num, long long* v)
{
    unsigned long long x;
    if (pb_field(p, len, num, &x, 0, 0) != 0)
        return false;
    *v = (long long)x;
    return true;
}

// string field num, control characters replaced by spaces ("" if missing)
inline std::string pb_str(const uint8_t* p, size_t len, unsigned num)
{
    const uint8_t* d;
    size_t n;
    if (pb_field(p, len, num, 0, &d, &n) != 2)
        return std::string();
    std::string s((const char*)d, n);
    for (size_t i = 0; i < s.size(); ++i)
        if ((unsigned char)s[i] < 0x20)
            s[i] = ' ';
    return s;
}

// ---- nav.state ----

inline void nav_write()
{
    char buf[900];
    ++g_nav.seq;
    int n = snprintf(buf, sizeof(buf),
                     "seq=%u\nstatus=%d\ntype=%d\nangle=%lld\nhas_angle=%d\ndist_m=%lld\ndist_text=%s\nunit=%d\nroad=%s\n"
                     "type2=%d\nroad2=%s\nlanes=%s\nexit=%d\ndest_m=%lld\neta_s=%lld\ndest_at=%lld\n",
                     g_nav.seq, g_nav.status, g_nav.type, g_nav.exit_angle, g_nav.has_angle ? 1 : 0, g_nav.dist_m,
                     g_nav.dist_text.substr(0, 16).c_str(), g_nav.unit, g_nav.road.substr(0, 120).c_str(), g_nav.type2,
                     g_nav.road2.substr(0, 120).c_str(), g_nav.lanes.c_str(), g_nav.exit_number,
                     g_nav.dest_m, g_nav.eta_s, g_nav.dest_at);
    if (n <= 0 || n >= (int)sizeof(buf)) return;
    // /dev/shmem has no rename(): written over the old bytes in one go, then cut to length. A reader in between sees at
    // worst a few old lines after the new ones for one 250 ms round, so the rest is blanked first.
    static int last = 0;
    int w = n;
    while (w < last && w < (int)sizeof(buf)) buf[w++] = '\n';
    const int fd = open(file(), O_WRONLY | O_CREAT, 0644);
    if (fd < 0) return;
    if (write(fd, buf, (size_t)w) == w) (void)!ftruncate(fd, n);
    close(fd);
    last = n;
}

// AASession navigation callback: one message of the navigation status channel
inline void nav_status(uint16_t id, const uint8_t* b, size_t len)
{
    long long x;
    const uint8_t* d;
    size_t n;
    if (id == kNavStatus) {
        if (pb_int(b, len, 1, &x)) {
            if (x != 1 && x != 3) {   // over: the next route does not start with this one's last arrow
                const unsigned seq = g_nav.seq;
                g_nav = NavInfo();
                g_nav.seq = seq;
            }
            g_nav.status = (int)x;
        }
    } else if (id == kNavState) {
        // first step = the next maneuver
        const uint8_t* st;
        size_t sn;
        if (!pb_sub(b, len, 1, &st, &sn))
            return;
        if (pb_sub(st, sn, 1, &d, &n)) { // maneuver
            g_nav.type = 0;
            g_nav.has_angle = false;
            g_nav.exit_number = 0;
            if (pb_int(d, n, 1, &x))
                g_nav.type = (int)x;
            if (pb_int(d, n, 2, &x))
                g_nav.exit_number = (int)x;
            if (pb_int(d, n, 3, &x)) {
                g_nav.exit_angle = x;
                g_nav.has_angle = true;
            }
        }
        if (pb_sub(st, sn, 2, &d, &n)) // road
            g_nav.road = pb_str(d, n, 1);
        else
            g_nav.road.clear(); // not the street of the step before
        // lanes of this step: field 3 repeated {1 repeated LaneDirection {1 shape, 2 highlighted}} -> "4h,1o,1o" (left to
        // right; per lane the highlighted direction, else the first; shape 1 straight, 2/3 slight, 4/5 normal, 6/7 sharp,
        // 8/9 u-turn left/right; h = highlighted, o = other)
        g_nav.lanes.clear();
        {
            const uint8_t* ln;
            size_t lnn;
            for (unsigned li = 0; li < 10 && pb_sub_nth(st, sn, 3, li, &ln, &lnn); ++li) {
                int shape = -1;
                bool hl = false;
                const uint8_t* dd;
                size_t dn;
                for (unsigned di = 0; di < 6 && pb_sub_nth(ln, lnn, 1, di, &dd, &dn); ++di) {
                    long long sh = 0, h = 0;
                    pb_int(dd, dn, 1, &sh);
                    pb_int(dd, dn, 2, &h);
                    if (h) {
                        shape = (int)sh;
                        hl = true;
                        break;
                    }
                    if (shape < 0)
                        shape = (int)sh;
                }
                char t[8];
                snprintf(t, sizeof(t), "%s%d%c", g_nav.lanes.empty() ? "" : ",", shape < 0 ? 0 : shape, hl ? 'h' : 'o');
                g_nav.lanes += t;
            }
        }
        // second step = the maneuver after the next one
        g_nav.type2 = -1;
        g_nav.road2.clear();
        const uint8_t* st2;
        size_t sn2;
        if (pb_sub_nth(b, len, 1, 1, &st2, &sn2)) {
            g_nav.type2 = 0;
            if (pb_sub(st2, sn2, 1, &d, &n) && pb_int(d, n, 1, &x))
                g_nav.type2 = (int)x;
            if (pb_sub(st2, sn2, 2, &d, &n))
                g_nav.road2 = pb_str(d, n, 1);
        }
        if (!g_nav.status)
            g_nav.status = 1;
    } else if (id == kNavCurrentPosition) {
        const uint8_t* sd;
        size_t sdn;
        if (pb_sub(b, len, 1, &sd, &sdn) && pb_sub(sd, sdn, 1, &d, &n)) { // step_distance.distance
            if (pb_int(d, n, 1, &x))
                g_nav.dist_m = x;
            g_nav.dist_text = pb_str(d, n, 2);
            if (pb_int(d, n, 3, &x))
                g_nav.unit = (int)x;
            // car 2026-11-30: the phone's text here is "0" at any distance: build it from the meters and the unit
            if (g_nav.dist_m > 0) {
                const double m = (double)g_nav.dist_m;
                char t[32];
                switch (g_nav.unit) {
                case 2: snprintf(t, sizeof(t), "%.0f", m / 1000.0); break;
                case 3: snprintf(t, sizeof(t), "%.1f", m / 1000.0); break;
                case 4: snprintf(t, sizeof(t), "%.0f", m / 1609.344); break;
                case 5: snprintf(t, sizeof(t), "%.1f", m / 1609.344); break;
                case 6: snprintf(t, sizeof(t), "%.0f", m * 3.28084); break;
                case 7: snprintf(t, sizeof(t), "%.0f", m * 1.09361); break;
                default: snprintf(t, sizeof(t), "%.0f", m); break;
                }
                g_nav.dist_text = t;
            }
        }
        // the first destination: metres and seconds to it, for the cluster's on-board computer; implausible ones are dropped
        g_nav.dest_m = g_nav.eta_s = -1;
        g_nav.dest_at = 0;
        if (pb_sub(b, len, 2, &sd, &sdn)) {
            if (pb_sub(sd, sdn, 1, &d, &n) && pb_int(d, n, 1, &x) && x >= 0 && x < 20000000)
                g_nav.dest_m = x;
            if (pb_int(sd, sdn, 3, &x) && x > 0 && x < 7 * 86400) {
                struct timespec t;
                clock_gettime(CLOCK_MONOTONIC, &t);
                g_nav.eta_s = x;
                g_nav.dest_at = t.tv_sec * 1000LL + t.tv_nsec / 1000000;
            }
        }
    } else if (id == kNextTurnEvent) {
        // old event numbers -> maneuver type for a left / right turn: {event, type if left, type if right}
        static const int legacy[][3] = {{1, 1, 1},    {2, 2, 2},    {3, 5, 6},    {4, 7, 8},    {5, 9, 10},
                                        {6, 11, 12},  {7, 15, 16},  {8, 23, 24},  {9, 25, 26},  {10, 27, 28},
                                        {11, 34, 32}, {12, 34, 32}, {13, 34, 32}, {14, 36, 36}, {16, 37, 37},
                                        {17, 38, 38}, {19, 39, 39}};
        long long side = 0, ev = 0;
        bool hs = pb_int(b, len, 2, &side); // turn_side: 1 left, 2 right
        int pl = 0, pr = 0;
        if (pb_int(b, len, 3, &ev))
            for (size_t i = 0; i < sizeof(legacy) / sizeof(legacy[0]); ++i)
                if (legacy[i][0] == ev) {
                    pl = legacy[i][1];
                    pr = legacy[i][2];
                }
        g_nav.type = hs && side == 1 ? pl : hs && side == 2 ? pr : (pl == pr ? pl : 0);
        g_nav.road = pb_str(b, len, 1);
        g_nav.has_angle = pb_int(b, len, 6, &x);
        if (g_nav.has_angle)
            g_nav.exit_angle = x;
        if (!g_nav.status)
            g_nav.status = 1;
    } else if (id == kNextTurnDistanceEvent) {
        if (pb_int(b, len, 1, &x))
            g_nav.dist_m = x;
        if (pb_int(b, len, 4, &x))
            g_nav.unit = (int)x;
        if (pb_int(b, len, 3, &x)) { // display distance in 1/1000 of the unit
            char t[32];
            if (g_nav.unit == 3 || g_nav.unit == 5) // km / mi with one decimal
                snprintf(t, sizeof(t), "%lld.%lld", x / 1000, (x % 1000) / 100);
            else
                snprintf(t, sizeof(t), "%lld", (x + 500) / 1000);
            g_nav.dist_text = t;
        }
    } else
        return;
    nav_write();
}

// The session ended: no directions.
inline void ended() {
    if (!*file()) return;
    g_nav = NavInfo();
    unlink(file());
}
}  // namespace navfile
}  // namespace nbt
#endif
