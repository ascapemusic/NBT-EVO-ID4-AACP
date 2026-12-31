// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu (the reader: nbt_screen_nav.h, and the way its readings are confirmed)
// Waze on the iPhone gives the car no route guidance, so its turn card is read off the CarPlay picture.
// The picture is copied out of the hardware decoder's buffer, in a thread of nbt-aad with a low priority.
//
// Two readings in a row that agree (or count down) count; written to nbt-aad-nav.state with src=screen, again every 5 s; 4 s
// without a card: status=0. Not read while Apple or Google Maps guide (nav.state without src=screen), while the menu's
// "Directions in cluster" row is off, and while CarPlay is not on the screen: the decoder is closed then, and the arrow
// goes after 4 s. The car's speed is not known here, so a card that hangs is not told from one that is right.
// The speed limit: the round sign in the same picture (nbt_sli.h), to nbt-aad-speedlimit for id4_cluster.cpp.
// The street name on the card (nbt_sn_name.h): two readings that agree; left out unless every letter is clear. Never into the log.
// Android Auto (signOnly): the phone tells its turns itself, so only the sign is read, and only while it guides a route
// (nav.state's status 1 or 3, at most 2 minutes old): the cluster shows the sign only then.
// With "Driver's side: Right" in the menu CarPlay's side bar is on the right, and the card is looked for further left.
// In the file "settings": NBT_WAZE=0 switches all of it off, NBT_WAZE_NAMES=0 only the names, NBT_SPEED_LIMIT=0 only the sign; NBT_SPEED_LIMIT=all reads the
// sign also while another app guides.
#include "cluster/screen_nav.hpp"
#include <fcntl.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "nbt_env.hpp"
#pragma GCC diagnostic ignored "-Wunused-function"
#include "nbt_screen_nav.h"
#include "nbt_sn_name.h"

namespace {
long long nowMs() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }
void say(const char* f, ...) {
    char b[200];
    va_list a;
    va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    printf("[ScreenNav] %s\n", b);
}
const char* signFile() {
    static char p[200];
    if (!p[0]) { const char* d = getenv("NBT_CLUSTER_RAM"); snprintf(p, sizeof p, "%s/nbt-aad-speedlimit", d && *d ? d : "/dev/shmem"); }
    return p;
}
const char* navFile() { const char* f = getenv("NBT_NAV_STATE"); return f ? f : ""; }
const char* iphoneFile() { const char* f = getenv("NBT_CP_NAV_STATE"); return f && *f ? f : navFile(); }   // nbt-carplay's
}
// /dev/shmem has no rename(): written in place, the rename of the file to itself does nothing
#define SLI_OUT_FILE signFile()
#define SLI_TMP_FILE signFile()
#include "nbt_sli.h"

namespace {
int readText(const char* path, char* b, size_t size) {
    const int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    const ssize_t n = read(fd, b, size - 1);
    close(fd);
    b[n > 0 ? n : 0] = 0;
    return n > 0;
}
// The menu's Cluster row: no file or a word it does not know = off (id4_cluster.cpp).
bool clusterOn() {
    char p[220], b[20];
    const char* d = getenv("NBT_CLUSTER_DIR");
    snprintf(p, sizeof p, "%s/cluster.type", d && *d ? d : "/dev/shmem");
    return readText(p, b, sizeof b) && (!strncmp(b, "auto", 4) || !strncmp(b, "6w", 2));
}
bool namesOn() {
    char p[220];
    const char* d = getenv("NBT_CLUSTER_DIR");
    snprintf(p, sizeof p, "%s/waze-names.off", d && *d ? d : "/dev/shmem");
    return access(p, F_OK) != 0;
}
// Apple or Google Maps guide: the iPhone's file says so, is not ours, has a turn in it and is fresh.
bool otherGuides() {
    char b[1000];
    struct stat st;
    if (stat(iphoneFile(), &st) || time(0) - st.st_mtime > 15 || !readText(iphoneFile(), b, sizeof b)) return false;
    if (!strstr(b, "\nstatus=1\n") || strstr(b, "\nsrc=screen")) return false;
    const char *type = strstr(b, "\ntype="), *dist = strstr(b, "\ndist_m=");
    return (type && atoi(type + 6)) || (dist && atol(dist + 8) > 0);
}
// The Android phone guides a route (id4_cluster.cpp asks the same).
bool aaRoute() {
    char b[1000];
    struct stat st;
    if (stat(navFile(), &st) || time(0) - st.st_mtime > 120 || !readText(navFile(), b, sizeof b)) return false;
    const char* s = !strncmp(b, "status=", 7) ? b - 1 : strstr(b, "\nstatus=");
    return s && (atoi(s + 8) == 1 || atoi(s + 8) == 3);
}
bool navIsOurs() { char b[1000]; return readText(navFile(), b, sizeof b) && strstr(b, "\nsrc=screen"); }
void navWrite(const sn_result* r, const char* road = "") {
    static unsigned seq = 0;
    static const sn_result none = sn_result();
    const sn_result* v = r ? r : &none;
    char buf[1000];
    const int n = snprintf(buf, sizeof buf,
        "seq=%u\nstatus=%d\ntype=%d\nangle=%d\nhas_angle=%d\ndist_m=%ld\ndist_text=%s\nunit=%d\nroad=%s\ntype2=-1\n"
        "road2=\nlanes=\nexit=%d\ndest_m=-1\neta_s=-1\nsrc=screen\n",
        ++seq, r != 0, v->type, v->angle, v->has_angle, v->dist_m, v->dist_text, v->unit, road, v->exit);
    // as nav_state_file.hpp: over the old bytes in one go, the rest blanked, then cut to length
    struct stat st;
    int w = n;
    if (!stat(navFile(), &st)) while (w < (int)st.st_size && w < (int)sizeof(buf)) buf[w++] = '\n';
    const int fd = open(navFile(), O_WRONLY | O_CREAT, 0644);
    if (fd < 0) return;
    if (write(fd, buf, (size_t)w) == w) (void)!ftruncate(fd, n);
    close(fd);
}

// the readings' state; one step with a picture (y) or without one; -> ms until the next picture is wanted
struct Readings {
    sn_result r, last, shown;
    int same, showing;
    long long seen, written;
    char road[SNN_NAME], name[SNN_NAME];                 // the name shown; the one last read ("" = not clear), how often in a row
    int names;
} g;
bool g_names = true;
// The reader takes O and I in a word all in capitals for figures (W1NDS0R). A word with three letters or more and no figure
// but 0 and 1: they are letters where a letter follows; at its end it is not clear (ECH0, BAB1) and the name is left out.
void capitals(char* n) {
    for (char* w = n; *w;) {
        char* e = w;
        int letters = 0, figures = 0, last = -1;
        for (; *e && *e != ' '; ++e) {
            const unsigned char c = (unsigned char)*e;
            if (c >= '0' && c <= '9') figures |= c <= '1' ? 1 : 2;
            else if ((c | 32) >= 'a' && (c | 32) <= 'z') { ++letters; last = (int)(e - w); }
        }
        if (letters >= 3 && figures == 1)
            for (char* p = w; p < e; ++p) {
                if (*p != '0' && *p != '1') continue;
                if (p - w > last) { *n = 0; return; }
                *p = *p == '0' ? 'O' : 'I';
            }
        w = *e ? e + 1 : e;
    }
}
// The card's street name after a good reading -> the one to show has changed. With the next turn's arrow (turn) the last
// turn's name goes at once.
bool nameStep(const uint8_t* y, int w, int h, bool turn) {
    char n[SNN_NAME] = "", was[SNN_NAME];
    const long long t = nowMs();
    if (g_names) { sn_name(y, w, h, w, n, sizeof n); capitals(n); }
    memcpy(was, g.road, sizeof was);
    g.names = strcmp(n, g.name) ? 1 : g.names + 1;
    memcpy(g.name, n, sizeof n);
    if (g.names >= 2) memcpy(g.road, n, sizeof n);
    else if (turn && strcmp(n, g.road)) g.road[0] = 0;
    if (!strcmp(was, g.road)) return false;
    if (g.road[0]) say("street name: read (%lld ms)", nowMs() - t);
    else say("street name: none, or not clear");
    return true;
}
int step(const uint8_t* y, int w, int h, long long now) {
    if (y) {
        const int ok = sn_read(y, w, h, w, &g.r);
        g.same = ok ? (g.same && sn_same(&g.last, &g.r, 1) ? g.same + 1 : 1) : 0;
        bool named = false;
        if (ok) {
            g.last = g.r;
            g.seen = now;
            named = nameStep(y, w, h, g.same >= 2 && (!g.showing || g.shown.type != g.r.type || g.r.dist_m > g.shown.dist_m + g.shown.dist_m / 10 + 20));
        }
        if (g.same >= 2) {
            const bool changed = !g.showing || named || !sn_same(&g.shown, &g.r, 0);
            if (changed && (!g.showing || g.shown.type != g.r.type || g.shown.exit != g.r.exit))
                say("turn type %d angle %d exit %d, %s (unit %d, %ld m)", g.r.type, g.r.angle, g.r.exit, g.r.dist_text, g.r.unit, g.r.dist_m);
            if (changed || now - g.written >= 5000) { navWrite(&g.r, g.road); g.shown = g.r; g.showing = 1; g.written = now; }
        }
    }
    if (g.showing && now - g.seen >= 4000) {
        navWrite(0);
        say("no card for 4 s");
        g.showing = 0;
        g.same = 0;
        g.names = 0;
        g.road[0] = g.name[0] = 0;
    }
    return g.same == 1 ? 150 : g.showing ? (g.shown.dist_m < 1000 ? 1000 : 2000) : 3000;
}
int signWanted() {                                       // 0 off, 1 while the card is read, 2 also while another app guides
    const char* e = getenv("NBT_SPEED_LIMIT");
    return !e || !*e ? 1 : !strcmp(e, "all") ? 2 : *e == '0' ? 0 : 1;
}
void forget() {
    if (g.showing && navIsOurs()) navWrite(0);
    memset(&g, 0, sizeof g);
    memset(&g_sli, 0, sizeof g_sli);
    unlink(signFile());
}
}  // namespace

namespace nbt {
void ScreenNav::start(Picture get, void* user, int w, int h, bool signOnly) {
    stop();
    if (!*navFile() || envFlag("NBT_WAZE") == 0 || (signOnly && !signWanted())) return;
    sign_only_ = signOnly;
    get_ = get; user_ = user; w_ = w; h_ = h; stop_ = false;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 256 * 1024);
    running_ = pthread_create(&thread_, &a, &entry, this) == 0;
    pthread_attr_destroy(&a);
}
void ScreenNav::stop() {
    if (!running_) return;
    stop_ = true;
    pthread_join(thread_, NULL);
    running_ = false;
}
void* ScreenNav::entry(void* self) { static_cast<ScreenNav*>(self)->run(); return NULL; }

void ScreenNav::run() {
    sched_param sp;
    int policy;
    if (pthread_getschedparam(pthread_self(), &policy, &sp) == 0 && sp.sched_priority > 8) {   // below iDrive's
        sp.sched_priority = 8;
        pthread_setschedparam(pthread_self(), policy, &sp);
    }
    const size_t ySize = (size_t)w_ * h_, cSize = ySize / 4;
    uint8_t* const y = (uint8_t*)malloc(ySize * 2);      // luma, NV12 chroma, then U and V apart
    if (!y) return;
    uint8_t *const uv = y + ySize, *const u = uv + ySize / 2, *const v = u + cSize;
    memset(&g, 0, sizeof g);
    const int sign = signWanted();
    const char* const side = getenv("NBT_DRIVER_SIDE");  // aa.sh, from the Settings page; nbt-carplay tells the iPhone the same
    sn_dock_right = side && !strcmp(side, "right");
    const char* const mini = getenv("NBT_MINI");
    sn_margin = mini && !strcmp(mini, "1") ? 40 : 0;     // the picture nbt-carplay asks the iPhone for (cp_airplay.c)
    const int names = envFlag("NBT_WAZE_NAMES");         // the file settings; else the menu's Settings page, each second
    bool on = false, other = false, first = true;
    long long looked = -10000, next = 0, since = nowMs(), copySum = 0, readSum = 0, most = 0;
    unsigned reads = 0;
    while (!stop_) {
        const long long now = nowMs();
        if (now - looked >= 1000) {
            looked = now;
            g_names = names >= 0 ? names != 0 : namesOn();
            const bool c = clusterOn() && (!sign_only_ || aaRoute()), o = c && !sign_only_ && otherGuides();
            if (c != on) {
                say(sign_only_ ? (c ? "a route: reads the speed limit sign off the picture" : "no route, or the cluster row is off")
                               : c ? "on: reads Waze's turn card off the picture" : "off: the cluster row is off");
                on = c;
                if (!c) forget();
            }
            if (o != other) { say(o ? "another app guides: its card is not read" : "no other app guides: reading"); other = o; forget(); }
        }
        if (on && (!other || sign == 2) && now >= next) {
            const bool got = get_(y, uv, w_, h_, user_);
            const long long t1 = nowMs();
            int gap = other || sign_only_ ? 2000 : step(got ? y : 0, w_, h_, t1);
            if (got && sign) {
                int alert;
                for (size_t i = 0; i < cSize; ++i) { u[i] = uv[2 * i]; v[i] = uv[2 * i + 1]; }
                sli_track(sli_analyze_yuv(y, w_, u, v, w_ / 2, w_, h_, &alert), 0, t1);
                const int s = g_sli.hits == 1 && g_sli.cand != g_sli.limit ? 150 : 2000;   // a new one: again at once
                if (s < gap) gap = s;
            }
            const long long t2 = nowMs(), took = t2 - now;
            if (got) {
                if (first) say("the first picture: copied in %lld ms, read in %lld ms", t1 - now, t2 - t1);
                first = false;
                ++reads; copySum += t1 - now; readSum += t2 - t1;
                if (took > most) most = took;
                if (gap < took * 10) gap = (int)(took * 10);    // a tenth of one processor at most
            } else if (gap > 500) gap = 500;
            next = now + gap;
        }
        if (now - since >= 60000) {
            if (reads) say("%u pictures in a minute, copied in %lld ms and read in %lld ms each, at most %lld", reads, copySum / reads, readSum / reads, most);
            since = now; copySum = readSum = most = 0; reads = 0;
        }
        usleep(50000);
    }
    forget();
    free(y);
}
}  // namespace nbt
