// SPDX-License-Identifier: GPL-3.0-only
// Host test: the iPhone's calls in the cluster and "the iPhone is connected" for iDrive (car/car_calls.hpp, car/phone_show.hpp),
// with the real MOST client on the fake DsiClient. Names, numbers and addresses in here are made up.
#undef NDEBUG
#include "car/car_calls.hpp"
#include "most_fixture.hpp"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <sys/stat.h>
#include <vector>

using namespace nbt;
using namespace nbt::most;
using nbt::car::CarCalls;

static const uint16_t kMe = 0x205D, kHmi = 0x2021, kUnit = 0x2040, kCluster = 0x0101;
static std::string g_ram, g_mark;
static int g_keys;
static void key(void*) { ++g_keys; }
static void put(const char* name, const std::string& text) {
    FILE* f = fopen((g_ram + name).c_str(), "w"); assert(f); fputs(text.c_str(), f); fclose(f);
}
static void rm(const char* name) { unlink((g_ram + name).c_str()); }
static std::string get(const std::string& path) {
    char b[300] = ""; FILE* f = fopen(path.c_str(), "r"); if (!f) return "(none)";
    const size_t n = fread(b, 1, sizeof(b) - 1, f); fclose(f); b[n] = 0; return b;
}

static size_t g_at;
static std::vector<Msg> sent() {
    std::vector<Msg> r;
    const std::vector<fake_dsi::Call> c = fake_dsi::snapshot();
    for (; g_at < c.size(); ++g_at) {
        if (c[g_at].kind != fake_dsi::Call::kRequest || c[g_at].id != kReqProcessMessage) continue;
        Msg m;
        assert(parseMessage(&c[g_at].payload[4], c[g_at].payload.size() - 4, m) && m.src == kMe);
        r.push_back(m);
    }
    return r;
}
static void from(uint16_t src, uint16_t dst, uint8_t fb, uint8_t inst, uint16_t fkt, const std::vector<uint8_t>& d, uint8_t op = kOpStatus) {
    Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0; m.dst = dst; m.src = src; m.fblock = fb; m.inst = inst; m.fkt = fkt; m.opType = op; m.hdrTag = 1; m.data = d;
    const std::vector<uint8_t> f = buildMessage(m);
    fake_dsi::data(kInfoMessage, &f[0], (uint32_t)f.size());
}
static std::vector<uint8_t> b1(int a, int b = -1) { std::vector<uint8_t> v(1, (uint8_t)a); if (b >= 0) v.push_back((uint8_t)b); return v; }
static bool contains(const Msg& m, const char* ascii) {   // as UTF-16
    std::vector<uint8_t> w;
    for (; *ascii; ++ascii) { w.push_back(0); w.push_back((uint8_t)*ascii); }
    for (size_t i = 0; i + w.size() <= m.data.size(); ++i) if (!memcmp(&m.data[i], &w[0], w.size())) return true;
    return false;
}
// the last list sent: content; its focus and format
struct Shown { Msg content; int focus, rows, format, variant, n; };
static Shown shown() {
    Shown s; s.focus = s.rows = s.format = s.variant = -1; s.n = 0;
    const std::vector<Msg> v = sent();
    for (size_t i = 0; i < v.size(); ++i) {
        const Msg& m = v[i];
        if (m.fblock != 0xCA || m.opType != kOpStatus) continue;
        assert(m.dst == kCluster && m.inst == 0);
        if (m.fkt == 0xC02) { s.content = m; ++s.n; }
        else if (m.fkt == 0xC03) { assert(m.data.size() == 7); s.rows = m.data[2]; s.focus = m.data[6]; }
        else if (m.fkt == 0xC01) { assert(m.data.size() == 14); s.format = m.data[1]; s.variant = m.data[12]; }
        else assert(!"another function");
    }
    return s;
}

static uint32_t now32() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }

struct Rig {
    Client c;
    CarCalls k;
    uint32_t t;
    Rig() : t(now32() + 100000) {
        fake_dsi::reset(); g_at = 0; g_keys = 0;
        assert(k.attach(c, g_ram, g_mark, &key, NULL));
        most_fixture::startClient(c);
        sent();
    }
    void run(uint32_t ms = 10, bool on = true, bool cp = true) { t += ms; k.service(t, on, cp); }
    void phoneButton() { assert(k.wheel(0x400, 1, t)); assert(k.wheel(0x400, 0, t)); }
    void truth(int real) {   // the unit tells iDrive
        std::vector<uint8_t> l(40, 0x11);
        const uint8_t a[6] = { 0xA0, 0, 0, 0, 0, 1 };
        memcpy(&l[8], a, 6); l[8 + 13] = real ? 0xBF : 0xB1;
        from(kUnit, kHmi, 0x54, 0, 0xC10, l);
        from(kUnit, kHmi, 0x50, 2, 0x700, b1(real));
    }
};
static int count(const std::vector<Msg>& v, uint8_t fb, uint16_t fkt) { int n = 0; for (size_t i = 0; i < v.size(); ++i) n += v[i].fblock == fb && v[i].fkt == fkt; return n; }

static void testConnected() {
    Rig r;
    r.truth(0);
    r.run(1000);
    assert(sent().empty() || true);
    r.run(1000);
    std::vector<Msg> v = sent();
    assert(!count(v, 0x50, 0x700));                           // the car's link not closed by us: nothing is said
    put("tel-phone", "A0:00:00:00:00:01\n");
    r.run(1000, false);
    v = sent();
    assert(v.size() == 1 && v[0].fblock == 0xCA && v[0].dst == kHmi && v[0].data[0] == 2);   // the setting is off: iDrive's messages neither
    r.run(1000, true, false);
    assert(sent().empty());                                   // no CarPlay
    r.run(1000);
    v = sent();
    assert(count(v, 0x54, 0xC10) == 1 && count(v, 0x50, 0x700) == 1 && count(v, 0x50, 0x446) == 0);
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].fblock == 0xCA) { assert(v[i].fkt == 1 && v[i].opType == kOpSet && v[i].dst == kHmi); continue; }
        assert(v[i].dst == kHmi && v[i].opType == kOpStatus);
        if (v[i].fblock == 0x54) assert(v[i].data.size() == 40 && v[i].data[21] == 0xBF && v[i].data[20] == 0x11);
        if (v[i].fkt == 0x700) assert(v[i].inst == 2 && v[i].data == b1(1));
    }
    assert(access(g_mark.c_str(), F_OK) == 0);
    r.run(1000);
    assert(sent().empty());                                   // once
    from(kMe, kHmi, 0x50, 2, 0x700, b1(1));                   // our own, seen again: nobody's truth
    r.run(1000);
    assert(sent().empty());
    r.truth(0);                                               // the unit tells iDrive: again
    r.run(1000);
    assert(count(sent(), 0x50, 0x700) == 1);
    from(kUnit, kMe, 0x50, 1, 0x700, b1(1));                  // the car's own telephone, another instance
    r.run(1000);
    // over: given back, the phone does not come: the truth after a while
    r.run(1000, true, false);
    rm("tel-phone");
    r.run(1000, true, false); r.run(20000, true, false);
    assert(!count(sent(), 0x50, 0x700));
    r.run(6000, true, false);
    v = sent();
    assert(count(v, 0x50, 0x700) == 1 && access(g_mark.c_str(), F_OK));
    for (size_t i = 0; i < v.size(); ++i) if (v[i].fkt == 0x700) assert(v[i].data == b1(0));
    // switched off in the menu while CarPlay goes on: the truth at once, and iDrive's messages are not asked for any more
    r.truth(0);
    put("tel-phone", "A0:00:00:00:00:01\n");
    r.run(1000);
    assert(count(sent(), 0x50, 0x700) == 1 && access(g_mark.c_str(), F_OK) == 0);
    r.run(1000, false);
    v = sent();
    assert(count(v, 0x50, 0x700) == 1 && access(g_mark.c_str(), F_OK));
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].fkt == 0x700) assert(v[i].data == b1(0));
        if (v[i].fblock == 0xCA) assert(v[i].dst == kHmi && v[i].data[0] == 2);
    }
    r.run(1000, false);
    assert(sent().empty());
    r.run(1000);
    assert(count(sent(), 0x50, 0x700) == 1);                  // and on again
    // a phone really is there: nothing of ours
    r.truth(1);
    put("tel-phone", "A0:00:00:00:00:01\n");
    r.run(1000); r.run(1000);
    assert(!count(sent(), 0x50, 0x700) && !r.k.wheel(0x400, 1, r.t) && !r.k.wheel(0x400, 0, r.t));
    rm("tel-phone");
}

static void testList() {
    Rig r;
    r.truth(0);
    put("tel-phone", "A0:00:00:00:00:01\n");
    assert(!r.k.wheel(0x400, 1, r.t) && !r.k.wheel(0xC30, 0x80, r.t));   // nothing known yet: iDrive's and the songs'
    r.run(1000); shown();
    assert(!r.k.wheel(0xC30, 0x80, r.t) && !r.k.wheel(0xC31, 1, r.t) && !r.k.wheel(0xC31, 0, r.t));
    r.k.wheel(0xC30, 0x7F, r.t);
    // no calls known
    r.phoneButton(); r.run();
    Shown s = shown();
    assert(s.n == 1 && s.format == 8 && contains(s.content, "No recent calls") && s.focus == 0 && r.k.busy());
    r.phoneButton(); r.run();
    assert(shown().format == 0 && !r.k.busy());
    // favourites, then the recent calls
    put("tel-favourites", "f\t0111\tFav\n");
    r.phoneButton(); r.run();
    assert(contains(shown().content, "Fav"));
    r.phoneButton(); r.run(); shown();
    put("tel-recents", "i\t+48 123\tAnna\nm\t0456\t\ni\t0;rm\tBad\n");
    assert(r.k.wheel(0x400, 1, r.t) && r.k.wheel(0x400, 1, r.t) && r.k.wheel(0x400, 0, r.t) && r.k.wheel(0x400, 0, r.t));   // copies
    r.run();
    s = shown();
    assert(s.n == 1 && s.rows == 3 && s.focus == 1 && s.format == 8 && contains(s.content, "Anna") && contains(s.content, "0456") && !contains(s.content, "123"));
    r.run(300);
    assert(shown().n == 1);                                   // once more: iDrive's own may have come between
    r.run(100);
    assert(shown().n == 0);
    from(kHmi, kCluster, 0xCA, 0, 0xC01, std::vector<uint8_t>(14, 0));
    r.run(100);
    assert(shown().n == 1);
    // the roller: moves, stops at the ends; copies count once
    assert(r.k.wheel(0xC30, 0x7E, r.t) && r.k.wheel(0xC30, 0x7E, r.t) && r.k.wheel(0xC30, 0x7F, r.t)); r.run();
    s = shown(); assert(s.focus == 2 && s.n == 0);
    r.k.wheel(0xC30, 0x80, r.t); r.k.wheel(0xC30, 0x7F, r.t); r.k.wheel(0xC30, 0x80, r.t); r.k.wheel(0xC30, 0x7F, r.t); r.run();
    assert(shown().focus == 1);
    // push: dials
    assert(r.k.wheel(0xC31, 1, r.t) && r.k.wheel(0xC31, 0, r.t)); r.run();
    assert(shown().format == 0 && get(g_ram + "tel-cmd") == "dial +48 123\n");
    struct stat st; assert(!stat((g_ram + "tel-cmd").c_str(), &st) && (st.st_mode & 077) == 0);
    rm("tel-cmd");
    // a number that is none
    r.phoneButton(); r.run();
    for (int i = 0; i < 2; ++i) { r.k.wheel(0xC30, 0x7E, r.t); r.k.wheel(0xC30, 0x7F, r.t); }
    r.k.wheel(0xC31, 1, r.t); r.k.wheel(0xC31, 0, r.t); r.run();
    assert(get(g_ram + "tel-cmd") == "(none)" && !r.k.busy());
    // closed by itself; then the roller is the songs' again
    r.phoneButton(); r.run(); r.run(4900); assert(r.k.busy()); r.run(200); assert(!r.k.busy());
    assert(!r.k.wheel(0xC30, 0x80, r.t));
    shown();
    // CarPlay ends while it is open
    r.phoneButton(); r.run(); assert(r.k.busy()); r.run(10, true, false); assert(!r.k.busy() && shown().format == 0);
    assert(!r.k.wheel(0x400, 1, r.t));
    rm("tel-recents"); rm("tel-favourites"); rm("tel-phone");
}

static void testCall() {
    Rig r;
    r.truth(0);
    put("tel-phone", "A0:00:00:00:00:01\n");
    r.run(1000); shown();
    put("tel-call", "2 1\n0123\n\n");
    r.run(250);
    Shown s = shown();
    assert(s.format == 9 && s.variant == 2 && s.focus == 2 && s.rows == 3 && contains(s.content, "0123") && contains(s.content, "Accept"));
    put("tel-call", "2 1\n0123\nAnna\n");
    r.run(250);
    assert(contains(shown().content, "Anna"));
    r.run(60000); assert(r.k.busy());                         // as long as it rings
    shown();
    assert(!r.k.wheel(0x400, 1, r.t));                        // the phone button answers, the way it did (main.cpp)
    r.k.wheel(0xC30, 0x80, r.t); r.k.wheel(0xC30, 0x7F, r.t); r.run();
    assert(shown().focus == -1);                              // the name cannot be chosen
    r.k.wheel(0xC31, 1, r.t); r.k.wheel(0xC31, 0, r.t); r.run();
    assert(g_keys == 1 && shown().format == 0);               // accepted
    put("tel-call", "4 1\n0123\nAnna\n");
    r.run(250);
    s = shown();
    assert(s.format == 9 && s.variant == 3 && s.rows == 3 && s.focus == 3 && contains(s.content, "Hang up"));
    r.run(5100); assert(!r.k.busy()); shown();
    assert(r.k.wheel(0xC30, 0x7E, r.t)); r.k.wheel(0xC30, 0x7F, r.t); r.run();
    assert(r.k.busy() && contains(shown().content, "Hang up"));   // a turn brings it back, no song is skipped
    put("tel-call", "0 0\n\n\n");
    r.run(250);
    s = shown();
    assert(s.variant == 1 && contains(s.content, "Call ended") && contains(s.content, "Anna"));
    r.run(3100); assert(!r.k.busy()); shown();
    // rejected
    put("tel-call", "2 1\n0123\nAnna\n"); r.run(250); shown();
    r.k.wheel(0xC30, 0x7E, r.t); r.k.wheel(0xC30, 0x7F, r.t); r.run(); assert(shown().focus == 3);
    r.k.wheel(0xC31, 1, r.t); r.k.wheel(0xC31, 0, r.t); r.run();
    assert(g_keys == 1 && get(g_ram + "tel-cmd") == "end\n"); rm("tel-cmd");
    put("tel-call", "0 0\n\n\n"); r.run(250); r.run(3100);
    // dialled from the phone, then up
    put("tel-call", "3 2\n0456\n\n"); r.run(250);
    assert(contains(shown().content, "Dialling"));
    put("tel-call", "4 2\n0456\n\n"); r.run(250);
    s = shown(); assert(s.rows == 2 && contains(s.content, "Hang up"));
    r.k.stop();
    std::vector<Msg> v = sent();
    assert(count(v, 0xCA, 0xC01) == 1 && count(v, 0x50, 0x700) == 1 && access(g_mark.c_str(), F_OK));
    rm("tel-call"); rm("tel-phone");
}

static void testLimits() {   // what the client lets through for this, and nothing else
    Rig r;
    Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0; m.src = 0; m.hdrTag = 1; m.data = b1(1);
    m.fblock = 0x50; m.inst = 2; m.fkt = 0x700; m.opType = kOpStatus; m.dst = kHmi;
    assert(r.c.send(m));
    m.fkt = 0x446; assert(!r.c.send(m));
    m.fkt = 0x700; m.inst = 1; assert(!r.c.send(m));
    m.inst = 2; m.opType = kOpSet; assert(!r.c.send(m));
    m.opType = kOpStatus; m.dst = kCluster; assert(!r.c.send(m));
    m.fblock = 0xCA; m.inst = 0; m.fkt = 0xC01; assert(r.c.send(m));
    m.dst = kHmi; assert(!r.c.send(m));
    m.fblock = 0x54; m.fkt = 0xC13; m.opType = kOpStartResultAck; assert(!r.c.send(m));
    assert(!r.c.allowExact(0x54, 0, 0xC13, 6, 0x1000, 0x2FFF));   // after start
}

int main() {
    char d[] = "/tmp/calls.XXXXXX";
    assert(mkdtemp(d));
    g_ram = std::string(d) + "/nbt-carplay-"; g_mark = std::string(d) + "/nbt-aad-phone-shown";
    testConnected();
    testList();
    testCall();
    testLimits();
    assert(!rmdir(d));
    printf("test_car_calls OK\n");
    return 0;
}
