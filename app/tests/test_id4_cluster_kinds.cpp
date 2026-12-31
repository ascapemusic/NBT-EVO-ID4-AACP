// SPDX-License-Identifier: GPL-3.0-only
// Host test of id4_cluster.cpp against one stand-in for each kind of cluster, by hand ("6wa") and with "auto": which fields the
// directions and the song end up in, and when. Then the MOST link or the cluster away for a while: all is drawn again, and
// what ended meanwhile is taken off the display. The clock runs kFast times as fast; each case is a process of its own.
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>
static const int kFast = 40;
static int fastClock(clockid_t c, struct timespec* t) {
    struct timespec r; const int e = clock_gettime(c, &r);
    const long long n = (r.tv_sec % 100000 * 1000000000LL + r.tv_nsec) * kFast;
    t->tv_sec = (time_t)(n / 1000000000LL); t->tv_nsec = (long)(n % 1000000000LL);
    return e;
}
static int fastUsleep(useconds_t us) { return usleep(us / kFast + 1); }
static unsigned fastSleep(unsigned s) { usleep(s * 1000000 / kFast); return 0; }
#define clock_gettime fastClock
#define usleep fastUsleep
#define sleep fastSleep
#include "../src/id4_cluster.cpp"
#include "cluster/nav_state_file.hpp"

enum Kind { kF36, kLateIc, kHudNow, kHudMinute, kHudLater, k6wb, kM, kMRoute, kMKnown, kSilent, kKinds };
static const char* const kNames[] = { "old IC (F36)", "0 x 0 and 176 x 126", "HUD's fields", "HUD's fields after a minute",
                                      "HUD's fields after three minutes", "6WB", "M cluster", "M cluster after a route in iDrive", "the same, found before", "never answers" };
static Kind g_kind;
static long long g_from;                       // the cluster is on since
static volatile bool g_linkUp = true, g_there = true;
static pthread_mutex_t g_tm = PTHREAD_MUTEX_INITIALIZER;
struct Sent { nbt::most::Msg m; long long at; };
static std::vector<Sent> g_sent;
static nbt::most::TapCb g_tap;
static void answer(uint16_t src, unsigned fkt, unsigned op, const std::vector<uint8_t>& d, nbt::most::MsgClass c = nbt::most::kNormal) {
    nbt::most::View v;
    memset(&v, 0, sizeof v);
    v.src = src; v.dst = 0x2058; v.fblock = 0x82; v.fkt = (uint16_t)fkt; v.op = (uint8_t)op;
    v.data = d.empty() ? (const uint8_t*)"" : &d[0]; v.len = d.size();
    g_tap(v, c, NULL);
}
// the size a field answers with; false: ErrorAck
static bool sizeOf(Kind k, unsigned h, int& w, int& y) {
    w = y = 0;
    switch (k) {
    case kF36: if (h == 5 || h == 6) { w = 126; y = 77; return true; } if (h == 2) { w = 250; y = 27; return true; } return false;
    case kLateIc: if (h == 5 || h == 6) { w = 176; y = 126; } else if (h == 2) { w = 260; y = 30; } return h < 0x18;
    case kHudNow: if (h == 4 || h == 5) { w = 176; y = 126; } else if (h == 0x15) { w = 286; y = 150; } return h < 0x18;
    case k6wb: if (h == 0x1F) { w = 221; y = 158; } return h >= 0x17 && h <= 0x35;
    case kM: if (h == 4 || h == 5) { w = 176; y = 126; } return h < 0x18;
    default: return false;
    }
}
namespace nbt {
DsiClient::DsiClient() {}
namespace most {
Client::Client() {}
bool Client::allowSend(uint8_t, uint8_t) { return true; }
bool Client::setTap(TapCb cb, void*) { g_tap = cb; return true; }
bool Client::start(const char*) { return true; }
LinkState Client::state() const { return g_linkUp ? kUp : kDetached; }
uint16_t Client::selfAddress() const { return 0x2058; }
bool Client::send(const Msg& m) {
    if (!g_linkUp) return false;
    if (!g_there) {                            // the ring is there, the terminal is not
        if (m.dst == 0x0101) answer(0x0101, m.fkt, 0xF, std::vector<uint8_t>(1, 1));
        else answer(m.dst, m.fkt, 0, std::vector<uint8_t>(), kTxStatus);
        return true;
    }
    Sent s; s.m = m; s.at = nowMs();
    pthread_mutex_lock(&g_tm); g_sent.push_back(s); pthread_mutex_unlock(&g_tm);
    if (m.fblock == 0x52 || g_kind == kSilent || m.inst) return true;
    if (m.fkt == 0 && m.opType == 1) { answer(0x0101, 0, 0xC, std::vector<uint8_t>(4, 0)); return true; }
    const long long on = nowMs() - g_from;
    const Kind k = g_kind == kHudMinute ? (on < 60000 ? kLateIc : kHudNow) : g_kind == kHudLater ? (on < 180000 ? kLateIc : kHudNow)
                 : g_kind == kMRoute || g_kind == kMKnown ? (on < 180000 ? kLateIc : kM) : g_kind;
    const unsigned h = (unsigned)(m.data[0] << 8 | m.data[1]);
    std::vector<uint8_t> d(m.data.begin(), m.data.begin() + 2);
    if (m.fkt == 0xC04) {
        int w, y;
        const bool ok = sizeOf(k, h, w, y) && (m.data.size() == 2 || k == kM);
        if (ok) { put16(d, w); put16(d, y); } else { d.push_back(6); d.push_back(1); }
        answer(0x0101, m.fkt, ok ? 0xD : 9, d);
        return true;
    }
    // a 6WA does not take the newer clusters' text, those answer it
    const bool newer = m.txType == 4, field = k == k6wb ? h >= 0x17 && h <= 0x35 : k == kM ? h >= 0x0C && h <= 0x14 : !newer && h < 0x18;
    if (field) answer(0x0101, m.fkt, 0xD, d);
    else if (k == k6wb || k == kF36) { d.push_back(6); d.push_back(1); answer(0x0101, m.fkt, 9, d); }
    return true;
}
}}
static std::string g_dir;
static void put(const char* name, const std::string& t) {
    FILE* f = fopen((g_dir + "/" + name).c_str(), "w"); assert(f); fputs(t.c_str(), f); fclose(f);
}
static std::string get(const char* name) {
    char b[60] = ""; FILE* f = fopen((g_dir + "/" + name).c_str(), "r"); if (!f) return "-";
    if (!fgets(b, sizeof b, f)) b[0] = 0;
    fclose(f); b[strcspn(b, "\n")] = 0; return b;
}
static std::vector<Sent> taken() { pthread_mutex_lock(&g_tm); std::vector<Sent> v; v.swap(g_sent); pthread_mutex_unlock(&g_tm); return v; }
static int count(const std::vector<Sent>& v, unsigned fkt, unsigned h, int value = -1) {
    int n = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        const nbt::most::Msg& m = v[i].m;
        if (m.fblock == 0x82 && !m.inst && m.fkt == fkt && m.data.size() > 1 && (unsigned)(m.data[0] << 8 | m.data[1]) == h && (value < 0 || m.data[2] == value)) ++n;
    }
    return n;
}
static std::string textOf(const nbt::most::Msg& m) { std::string s; for (size_t k = 3; k < m.data.size(); ++k) if (m.data[k] >= 0x20) s += (char)m.data[k]; return s; }
// when `text` was first sent to field h, in seconds of the cluster; -1 never
static int firstAt(const std::vector<Sent>& v, unsigned h, const char* text) {
    for (size_t i = 0; i < v.size(); ++i) {
        const nbt::most::Msg& m = v[i].m;
        if (m.fblock == 0x82 && !m.inst && m.fkt == 0x210 && (unsigned)(m.data[0] << 8 | m.data[1]) == h && textOf(m) == text) return (int)((v[i].at - g_from) / 1000);
    }
    return -1;
}
static std::string lastText(const std::vector<Sent>& v, unsigned h) {
    std::string s = "?";
    for (size_t i = 0; i < v.size(); ++i) if (v[i].m.fblock == 0x82 && !v[i].m.inst && v[i].m.fkt == 0x210 && (unsigned)(v[i].m.data[0] << 8 | v[i].m.data[1]) == h) s = textOf(v[i].m);
    return s;
}
static void start(Kind k, const char* type) {
    char t[] = "/tmp/id4kindsXXXXXX";
    assert(mkdtemp(t)); g_dir = t;
    setenv("NBT_CLUSTER_DIR", t, 1); setenv("NBT_CLUSTER_RAM", t, 1); setenv("NBT_NAV_STATE", (g_dir + "/nbt-aad-nav.state").c_str(), 1);
    char s[60]; snprintf(s, sizeof s, "connected %d 1 0 0 0 aa\n", (int)getpid()); put("nbt-aad-state", s);
    put("song-info.on", "on\n");
    put("nbt-aad-media.state", "seq=1\ntrack=1\nstate=2\nposition=5\nduration=600\ntitle=A Song\nartist=\n");
    put("cluster.type", std::string(type) + "\n");
    if (k == kMKnown) put("cluster.auto", "hud\n");
    assert(freopen((g_dir + "/log").c_str(), "w", stdout));
    g_kind = k; g_from = nowMs();
    struct R { static void* run(void*) { char a[] = "x", b[] = "--id4-cluster"; char* v[] = { a, b }; nbt::runId4ClusterCommand(2, v); return 0; } };
    pthread_t th; pthread_create(&th, NULL, R::run, NULL);
}
static void nav(const char* road, int status = 1) {
    char b[200]; snprintf(b, sizeof b, "seq=1\nstatus=%d\ntype=8\ndist_m=400\ndist_text=400\nunit=1\nroad=%s\ndest_m=9000\neta_s=900\n", status, road);
    put("nbt-aad-nav.state", b);
}
static int logged(const char* what) {
    int n = 0; char l[400]; fflush(stdout);
    FILE* f = fopen((g_dir + "/log").c_str(), "r"); assert(f);
    while (fgets(l, sizeof l, f)) if (strstr(l, what)) ++n;
    fclose(f); return n;
}
#define WANT(c) do { if (!(c)) { fprintf(stderr, "  line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

static int kind(Kind k, bool isAuto) {
    int bad = 0;
    start(k, isAuto ? "auto" : "6wa");
    if (k == kMRoute || k == kMKnown) { sleep(178); if (k == kMKnown && isAuto) WANT(get("cluster.auto").compare(0, 3, "hud") == 0 && firstAt(taken(), 2, "A Song") < 0); sleep(7); ++g_bmwResults; g_bmwUntil = nowMs() + 5000; sleep(105); }
    else sleep(290);
    const std::vector<Sent> v = taken();
    const int ic = firstAt(v, 2, "A Song"), hud = firstAt(v, 0x0C, "A Song"), wb = firstAt(v, 0x1A, "A Song");
    const std::string found = get("cluster.auto");
    fprintf(stderr, "%-34s %-4s: song in field 02 after %d s, 0C after %d s, 1A after %d s; kept: %s\n", kNames[k], isAuto ? "auto" : "6wa", ic, hud, wb, found.c_str());
    switch (k) {
    case kF36: WANT(ic >= 0 && ic < 20 && hud < 0); if (isAuto) WANT(found == "6wa ic"); break;
    case kLateIc:                                    // several answers in a row, not the first
        WANT(ic >= 60 && ic < 140 && hud < 0 && wb < 0); if (isAuto) WANT(found == "6wa ic");
        WANT(logged("size of field 02: 260 x 30") == 1);
        break;
    case kHudNow: WANT(hud >= 0 && hud < 60 && ic < 0); if (isAuto) WANT(found == "6wa hud"); break;
    case kHudMinute: WANT(hud >= 60 && hud < 110 && ic < 0); if (isAuto) WANT(found == "6wa hud"); break;
    case kHudLater: WANT(hud >= 180 && hud < 260); WANT(lastText(v, 0x0C) == "A Song"); if (isAuto) WANT(found == "6wa hud"); break;
    case k6wb: if (isAuto) WANT(wb >= 0 && wb < 20 && ic < 0 && hud < 0 && found == "6wb"); break;
    case kM: if (isAuto) WANT(ic < 0 && found == "hud"); break;
    case kMRoute: if (isAuto) WANT(found == "hud" && lastText(v, 0x0C) == "A Song"); break;
    case kMKnown: if (isAuto) WANT(found == "hud" && ic < 0 && lastText(v, 0x0C) == "A Song"); break;
    case kSilent: WANT(ic < 0 && hud < 0 && wb < 0); if (isAuto) WANT(found == "-"); break;
    case kKinds: break;
    }
    return bad;
}

// how: the link or the cluster goes. then: what happens meanwhile
static int away(bool link, int then) {
    int bad = 0;
    start(kF36, "6wa");
    if (then != 2) nav("Main St");
    sleep(8);
    std::vector<Sent> v = taken();
    if (then == 2) WANT(lastText(v, 2) == "A Song"); else WANT(lastText(v, 2) == "Main St" && count(v, 0x21D, 5) + count(v, 0x21D, 6));
    if (then == 1) {                                 // arrival time too
        const uint8_t d[] = { 0, 0, 0, 22, 30, 20 };
        nbt::most::View c; memset(&c, 0, sizeof c);
        c.src = 0x0101; c.fblock = 0xE0; c.fkt = 0x515; c.op = 0xC; c.data = d; c.len = sizeof d;
        g_tap(c, nbt::most::kNormal, NULL); sleep(5);
        put("song-info.on", ""); unlink((g_dir + "/song-info.on").c_str());
    }
    (link ? g_linkUp : g_there) = false;
    if (!link) nav("Main Rd");                       // something is sent, and the cluster does not know it
    sleep(6);
    if (then == 0 || then == 3) nav("Main St");
    if (then == 1) nav("Main St", 2);
    if (then == 2) unlink((g_dir + "/nbt-aad-nav.state").c_str());
    sleep(3);
    if (then == 3) { g_bmwUntil = nowMs() + 40000; ++g_bmwResults; }   // a route in iDrive
    taken();
    (link ? g_linkUp : g_there) = true;
    sleep(24);
    v = taken();
    fprintf(stderr, "%s away, %s: %d messages after it\n", link ? "link" : "cluster", then == 0 ? "the same route" : then == 1 ? "the route ended" : then == 2 ? "a song" : "iDrive's route", (int)v.size());
    if (then == 0) WANT(lastText(v, 2) == "Main St" && lastText(v, 3) == "400" && lastText(v, 4) == "m" && count(v, 0x204, 1, 1) && count(v, 0x21D, 5) + count(v, 0x21D, 6));
    if (then == 1) {
        WANT(lastText(v, 2) == "" && count(v, 0x220, 5) && count(v, 0x204, 1, 0));
        int cleared = 0; for (size_t i = 0; i < v.size(); ++i) if (v[i].m.fblock == 0x52 && v[i].m.fkt == 0xD10 && v[i].m.data[0] == 0xFF) ++cleared;
        WANT(cleared == 1);
    }
    if (then == 2) WANT(lastText(v, 2) == "A Song" && count(v, 0x204, 1, 1));
    if (then == 3) { int n = 0; for (size_t i = 0; i < v.size(); ++i) if (v[i].m.fkt && v[i].m.fkt != 0xC04) ++n; WANT(n == 0); }
    if (then == 0) {                                 // once, and then only what changes
        sleep(40); v = taken(); WANT(count(v, 0x204, 1) == 0);
    }
    return bad;
}

int main(int argc, char** argv) {
    int failed = 0, running = 0, st;
    const int only = argc > 1 ? atoi(argv[1]) : -1;
    for (int i = 0; i < 2 * kKinds + 8; ++i) {
        if (only >= 0 && i != only) continue;
        fflush(stdout);
        if (running == 2) { wait(&st); failed += st != 0; --running; }
        if (!fork()) {
            const int bad = i < 2 * kKinds ? kind((Kind)(i / 2), i % 2) : away(i < 2 * kKinds + 4, (i - 2 * kKinds) % 4);
            if (bad) fprintf(stderr, "  FAILED: case %d\n", i);
            std::string rm = "rm -rf " + g_dir;
            if (system(rm.c_str())) {}
            _exit(bad);
        }
        ++running;
    }
    while (running-- > 0) { wait(&st); failed += st != 0; }
    printf("[%s] test_id4_cluster_kinds\n", failed ? "FAIL" : "PASS");
    return failed ? 1 : 0;
}
