// SPDX-License-Identifier: GPL-3.0-only
// Host test: the iPhone's Telephone and Audio unticked in the car's Bluetooth settings while CarPlay runs, and given back
// (car/phone_link.hpp), with the real MOST client on the fake DsiClient and a made-up Bluetooth unit. Addresses are made up.
#undef NDEBUG
#include "car/car_calls.hpp"
#include "car/phone_link.hpp"
#include "most_fixture.hpp"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <vector>

using namespace nbt;
using namespace nbt::most;
using nbt::car::CarCalls;
using nbt::car::PhoneLink;

static const uint16_t kMe = 0x205D, kHmi = 0x2021, kUnit = 0x2040;
static const uint8_t kA[6] = { 0xA0, 0, 0, 0, 0, 1 }, kB[6] = { 0xB0, 0, 0, 0, 0, 2 };
static std::string g_dir;
static std::string file(const char* n) { return g_dir + "/" + n; }
static std::string get(const char* n) {
    char b[300] = ""; FILE* f = fopen(file(n).c_str(), "r"); if (!f) return "-";
    const size_t k = fread(b, 1, sizeof(b) - 1, f); fclose(f); b[k] = 0; return b;
}
static void put(const char* n, const char* t) { FILE* f = fopen(file(n).c_str(), "w"); assert(f); fputs(t, f); fclose(f); }
static void rm(const char* n) { unlink(file(n).c_str()); }

static void from(uint16_t src, uint16_t dst, uint16_t fkt, uint8_t op, const uint8_t* d, size_t n) {
    Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0; m.dst = dst; m.src = src; m.fblock = 0x54; m.inst = 0; m.fkt = fkt; m.opType = op; m.hdrTag = 1;
    m.data.assign(d, d + n);
    const std::vector<uint8_t> f = buildMessage(m);
    fake_dsi::data(kInfoMessage, &f[0], (uint32_t)f.size());
}
static void registry() {
    std::vector<uint8_t> p;
    putLe32(p, 1); putLe16(p, kUnit); putLe16(p, registryKey(0x54, 0));
    fake_dsi::data(kAttrRegistry, &p[0], (uint32_t)p.size());
}
static void menu(const uint8_t a[6], uint8_t sel) {   // the driver, in iDrive's Bluetooth settings
    uint8_t d[9] = { 0, 7 };
    memcpy(d + 2, a, 6); d[8] = sel;
    from(kHmi, kUnit, 0xC13, kOpStartResultAck, d, 9);
}

// The unit: what it is asked, in short, and how it answers. "13:00" = selection 00, "12:03" = audio disconnected, "11:01" ...
struct Unit {
    bool alive, selAnswers, linkAnswers, refuses;
    uint8_t linkResult;
    int sel;                       // what the phone has
    std::string log;
    uint8_t addr[6];
} g_u;
static std::string g_synced;       // what the kept file held when the disk was told to write everything
static int g_syncs = 0;
extern "C" void sync() throw() { ++g_syncs; g_synced = get("phone-ticks.off"); }
static uint32_t now32() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
static bool asked(uint32_t id, const std::vector<uint8_t>& p, void*) {
    if (id != kReqProcessMessage) return true;
    Msg m;
    assert(parseMessage(&p[4], p.size() - 4, m));
    if (m.fblock != 0x54 || m.opType != kOpStartResultAck) return true;
    assert(m.src == kMe && m.dst == kUnit && m.inst == 0 && m.data.size() == 9 && m.data[0] >= 1);   // clear of iDrive's own handles
    char t[16];
    snprintf(t, sizeof(t), "%02X:%02X ", m.fkt & 0xFF, m.data[8]);
    g_u.log += t;
    memcpy(g_u.addr, &m.data[2], 6);
    // written before anything is taken off
    if (m.fkt == 0xC13 && !(m.data[8] & 0x03)) assert(get("phone-ticks.off") != "-" && g_synced == get("phone-ticks.off"));
    if (!g_u.alive) return true;
    uint8_t r[9];
    memcpy(r, &m.data[0], 9);
    if (m.fkt == 0xC13) {
        if (g_u.refuses) { from(kUnit, kMe, 0xC13, kOpErrorAck, r, 3); return true; }
        const bool same = g_u.sel == m.data[8];
        g_u.sel = m.data[8];
        if (g_u.selAnswers && !same) from(kUnit, kMe, 0xC13, kOpResultAck, r, 2);
    } else if (g_u.linkAnswers) {
        r[8] = g_u.linkResult;
        from(kUnit, kMe, m.fkt, kOpResultAck, r, 9);
    }
    return true;
}
static std::string told() { const std::string s = g_u.log; g_u.log.clear(); return s; }

struct Rig {
    Client c;
    PhoneLink k;
    uint32_t t;
    explicit Rig(bool reg = true, int sel = 3) : t(now32() + 100000) {
        fake_dsi::reset();
        g_u.alive = g_u.selAnswers = g_u.linkAnswers = true; g_u.refuses = false; g_u.linkResult = 0; g_u.sel = sel; g_u.log.clear();
        assert(k.attach(c, g_dir, file("bt-phone"), file("mark")));
        most_fixture::startClient(c);
        fake_dsi::setRequestHook(&asked, NULL);
        if (reg) registry();
    }
    void run(uint32_t ms, bool cp) { for (uint32_t e = t + ms; t < e;) { t += 250; k.service(t, cp); } }
};
static void session(const char* how) { put("bt-phone", (std::string("A0:00:00:00:00:01 ") + how + "\n").c_str()); }
static void clean() { rm("bt-phone"); rm("phone-ticks.user"); rm("phone-ticks.off"); rm("mark"); }

static void testBoth() {
    Rig r;
    r.run(2000, false);
    assert(told() == "" && !r.k.off());
    r.run(1000, true);                                        // a session, but nobody has said which iPhone
    assert(told() == "");
    session("both");
    r.run(1000, false);                                       // no session with its own sound (Bluetooth sound, or no CarPlay)
    assert(told() == "" && get("mark") == "-");
    r.run(1000, true);
    assert(told() == "13:00 12:03 " && !memcmp(g_u.addr, kA, 6) && r.k.off());
    assert(get("phone-ticks.off") == "a0:00:00:00:00:01 03\n" && get("mark") == "both\n");
    struct stat st; assert(!stat(file("phone-ticks.off").c_str(), &st) && (st.st_mode & 077) == 0);
    r.run(600000, true);
    assert(told() == "" && g_syncs == 1);                     // once
    rm("bt-phone");
    r.run(3500, false);
    assert(told() == "" && r.k.off());                        // another session may follow at once
    session("both");
    r.run(5000, true);
    assert(told() == "");                                     // it did: nothing changes
    rm("bt-phone");
    r.run(6000, false);
    assert(told() == "13:03 11:03 11:01 " && !r.k.off() && g_u.sel == 3);
    assert(get("phone-ticks.off") == "-" && get("mark") == "-");
    r.run(60000, false);
    assert(told() == "");
    session("both");                                          // the next drive
    r.run(1000, true);
    assert(told() == "13:00 12:03 ");
    r.k.stop();                                               // our end in the middle
    assert(told() == "13:03 11:03 11:01 " && get("phone-ticks.off") == "-" && get("mark") == "-");
    r.k.stop();
    assert(told() == "");
    clean();
}

static void testStages() {                                    // the data link over Bluetooth is alive: Audio stays until it has ended
    Rig r;
    session("tel");
    r.run(20000, true);
    assert(told() == "13:02 " && get("mark") == "tel\n" && get("phone-ticks.off") == "a0:00:00:00:00:01 03\n");
    session("both");
    r.run(2000, true);
    assert(told() == "13:00 12:03 " && get("mark") == "both\n");
    rm("bt-phone");
    r.run(10000, false);
    assert(told() == "13:03 11:03 11:01 ");
    session("tel");                                           // and one that stays with Telephone
    r.run(20000, true);
    rm("bt-phone");
    r.run(10000, false);
    assert(told() == "13:02 13:03 11:03 11:01 ");
    clean();
}

static void testNoAnswer() {
    {   // it has them off already: not answered
        Rig r(true, 0);
        const uint8_t s = 0; from(kUnit, kHmi, 0x201, kOpStatus, &s, 1);     // it is alive
        session("both");
        r.run(15000, true);
        assert(told() == "13:00 13:00 13:00 12:03 ");
        rm("bt-phone");
        r.run(10000, false);
        assert(told() == "13:03 11:03 11:01 ");
        clean();
    }
    {   // a car that knows nothing of this
        Rig r;
        const uint8_t s = 0; from(kUnit, kHmi, 0x201, kOpStatus, &s, 1);
        g_u.alive = false;
        session("both");
        r.run(120000, true);
        assert(told() == "13:00 13:00 13:00 12:03 12:03 12:03 ");
        rm("bt-phone");
        r.run(120000, false);
        assert(told() == "13:03 13:03 13:03 11:03 11:01 " && !r.k.off() && get("phone-ticks.off") == "-" && get("mark") == "-");
        clean();
    }
    {   // refused
        Rig r;
        g_u.refuses = true;
        session("tel");
        r.run(120000, true);
        rm("bt-phone");
        r.run(120000, false);
        assert(told() == "13:02 13:02 13:02 13:03 13:03 13:03 11:03 11:01 " && get("phone-ticks.off") == "-");
        clean();
    }
    {   // the phone is not there any more, for the disconnect and for the connect
        Rig r;
        g_u.linkResult = 5;
        session("both");
        r.run(60000, true);
        assert(told() == "13:00 12:03 ");
        rm("bt-phone");
        r.run(30000, false);
        assert(told() == "13:03 11:03 11:01 " && g_u.sel == 3 && get("phone-ticks.off") == "-");
        clean();
    }
    {   // it did take them off and then says nothing: asked for again, and kept for the next start
        Rig r;
        session("both");
        r.run(2000, true);
        assert(told() == "13:00 12:03 ");
        g_u.alive = false;
        rm("bt-phone");
        r.run(20000, false);
        assert(told() == "13:03 13:03 13:03 " && r.k.off());
        r.run(600000, false);
        assert(told() == "13:03 13:03 13:03 13:03 13:03 13:03 13:03 13:03 13:03 13:03 13:03 13:03 " && !r.k.off());
        assert(get("phone-ticks.off") == "a0:00:00:00:00:01 03\n" && get("mark") == "-");
        Rig next(true, 0);
        next.run(3000, false);
        assert(told() == "13:03 11:03 11:01 " && g_u.sel == 3 && get("phone-ticks.off") == "-");
        clean();
    }
    {   // no answer at our end
        Rig r;
        session("both");
        r.run(2000, true);
        g_u.alive = false;
        told();
        r.k.stop();
        assert(told() == "13:03 11:03 11:01 " && get("phone-ticks.off") == "a0:00:00:00:00:01 03\n");
        clean();
    }
}

static void testPowerCut() {
    put("phone-ticks.off", "a0:00:00:00:00:01 07\n");
    put("mark", "both\n");
    {   // the Bluetooth unit is not there yet
        Rig r(false, 4);
        r.run(60000, false);
        assert(told() == "" && r.k.off() && get("phone-ticks.off") != "-");
        r.k.stop();                                           // and we end: kept
        assert(told() == "" && get("phone-ticks.off") != "-");
        r.k.service(r.t, false);
        registry();
        g_u.alive = false;                                    // there, but not ready
        r.run(20000, false);
        assert(get("phone-ticks.off") != "-");
        g_u.alive = true;
        r.run(10000, false);
        const std::string s = told();
        assert(s.size() > 18 && s.substr(s.size() - 18) == "13:07 11:03 11:01 " && g_u.sel == 7 && get("phone-ticks.off") == "-" && get("mark") == "-");
    }
    put("phone-ticks.off", "a0:00:00:00:00:01 03\n");
    {   // CarPlay by cable is there first: they stay off, and come back after it
        Rig r(false, 0);
        session("both");
        r.run(1000, true);
        assert(told() == "");
        const uint8_t s = 0; from(kUnit, kHmi, 0x201, kOpStatus, &s, 1);
        r.run(15000, true);
        assert(told() == "13:00 13:00 13:00 12:03 " && get("phone-ticks.off") == "a0:00:00:00:00:01 03\n");
        rm("bt-phone");
        r.run(10000, false);
        assert(told() == "13:03 11:03 11:01 ");
    }
    put("phone-ticks.off", "a0:00:00:00:00:01 03\n");
    {   // ended before anything was answered: not taken as given back
        Rig r(true, 0);
        g_u.alive = false;
        r.run(250, false);
        r.k.stop();
        assert(get("phone-ticks.off") != "-");
    }
    {   // refused for a while after our start: not taken as given back, asked for again
        put("phone-ticks.off", "a0:00:00:00:00:01 03\n");
        Rig r(true, 0);
        g_u.refuses = true;
        r.run(60000, false);
        assert(get("phone-ticks.off") == "a0:00:00:00:00:01 03\n" && r.k.off());
        g_u.refuses = false;
        r.run(70000, false);
        const std::string s = told();
        assert(s.size() > 18 && s.substr(s.size() - 18) == "13:03 11:03 11:01 " && g_u.sel == 3 && get("phone-ticks.off") == "-" && !r.k.off());
    }
    {   // refused for good: kept for the next start
        put("phone-ticks.off", "a0:00:00:00:00:01 03\n");
        Rig r(true, 0);
        g_u.refuses = true;
        r.run(900000, false);
        assert(!r.k.off() && get("phone-ticks.off") == "a0:00:00:00:00:01 03\n" && get("mark") == "-");
    }
    {   // refused after our start while another iPhone's session waits: one try, then it is the other one's turn
        put("phone-ticks.off", "b0:00:00:00:00:02 03\n");
        Rig r(true, 0);
        g_u.refuses = true;
        session("both");
        r.run(20000, true);
        assert(get("phone-ticks.off").compare(0, 2, "a0") == 0);   // the other one's session is at work: his ticks are taken off
        g_u.refuses = false;
        rm("bt-phone");
    }
    put("phone-ticks.off", "rubbish\n");
    {
        Rig r;
        r.run(10000, false);
        assert(told() == "" && !r.k.off());
    }
    clean();
}

static void testDriver() {
    {   // Telephone unticked by hand: it stays that way, over a restart too
        Rig r;
        menu(kA, 0x02); g_u.sel = 2;
        r.run(1000, false);
        assert(get("phone-ticks.user") == "a0:00:00:00:00:01 02\n");
    }
    {
        Rig r(true, 2);
        session("tel");
        r.run(20000, true);
        assert(told() == "" && !r.k.off() && get("mark") == "-");   // nothing to do yet
        session("both");
        r.run(2000, true);
        assert(told() == "13:00 12:03 ");
        rm("bt-phone");
        r.run(10000, false);
        assert(told() == "13:02 11:03 " && g_u.sel == 2);
        // iDrive's late echo is no choice; much later it is one
        menu(kA, 0x00); r.run(1000, false);
        assert(get("phone-ticks.user") == "a0:00:00:00:00:01 02\n");
        r.run(40000, false);
        menu(kA, 0x00); g_u.sel = 0; r.run(1000, false);
        assert(get("phone-ticks.user") == "a0:00:00:00:00:01 00\n");
        session("both");
        r.run(10000, true);
        assert(told() == "" && !r.k.off());                   // both unticked: left alone
        rm("bt-phone");
        r.run(10000, false);
        assert(told() == "");
    }
    rm("phone-ticks.user");
    {   // ticked while CarPlay runs: for later
        Rig r;
        menu(kA, 0x02); g_u.sel = 2;
        session("both");
        r.run(2000, true);
        assert(told() == "13:00 12:03 ");
        menu(kA, 0x00); r.run(5000, true);                    // iDrive sends ours back: nothing
        assert(told() == "" && get("phone-ticks.off") == "a0:00:00:00:00:01 02\n");
        menu(kA, 0x01); g_u.sel = 1;
        r.run(5000, true);
        assert(told() == "13:00 12:03 " && get("phone-ticks.off") == "a0:00:00:00:00:01 03\n" && get("phone-ticks.user") == "a0:00:00:00:00:01 03\n");
        for (int i = 0; i < 10; ++i) { menu(kA, 0x03); g_u.sel = 3; r.run(5000, true); }
        assert(told() == "13:00 12:03 13:00 12:03 13:00 12:03 13:00 12:03 ");   // not for ever
        menu(kB, 0x02); r.run(1000, true);                    // another phone
        assert(told() == "" && get("phone-ticks.user") == "b0:00:00:00:00:02 02\na0:00:00:00:00:01 03\n");
        rm("bt-phone");
        r.run(10000, false);
        r.run(20000, false);
        assert(g_u.sel == 3 && !r.k.off() && get("phone-ticks.off") == "-");
        told();
    }
    {   // he ticks it himself right after CarPlay: ours stays without an answer, and is not asked for all the time
        Rig r;
        session("both");
        r.run(2000, true);
        rm("bt-phone");
        r.run(1000, false);
        menu(kA, 0x03); g_u.sel = 3;
        const uint8_t s = 0; from(kUnit, kHmi, 0x201, kOpStatus, &s, 1);
        told();
        r.run(30000, false);
        assert(told() == "13:03 13:03 13:03 11:03 11:01 " && !r.k.off() && get("phone-ticks.off") == "-");
    }
    clean();
}

static void testOthers() {
    {   // the other ticks as the car's list has them, and the additional telephone
        Rig r(true, 0x16);
        std::vector<uint8_t> l(60, 0);
        memcpy(&l[30], kA, 6); l[30 + 13] = 0xB1; l[30 + 12] = 0x08; l[30 + 11] = 0x08;
        from(kUnit, kHmi, 0xC10, kOpStatus, &l[0], l.size());
        session("both");
        r.run(2000, true);
        assert(told() == "13:04 12:03 " && get("phone-ticks.off") == "a0:00:00:00:00:01 16\n");
        rm("bt-phone");
        r.run(10000, false);
        assert(told() == "13:16 11:03 11:02 " && g_u.sel == 0x16);
        clean();
    }
    {   // another iPhone's session: the first one gets its own back first
        Rig r;
        session("both");
        r.run(2000, true);
        assert(told() == "13:00 12:03 ");
        put("bt-phone", "B0:00:00:00:00:02 both\n");
        g_u.sel = 0;
        r.run(3000, true);
        const std::string s = told();
        assert(s == "13:03 11:03 11:01 13:00 12:03 " && !memcmp(g_u.addr, kB, 6) && get("phone-ticks.off") == "b0:00:00:00:00:02 03\n");
        rm("bt-phone");
        r.run(10000, false);
        assert(told() == "13:03 11:03 11:01 ");
        clean();
    }
    {   // the car's link is away for a while
        Rig r;
        session("both");
        fake_dsi::detach();
        r.run(5000, true);
        assert(told() == "");
        fake_dsi::attach(); most_fixture::registered(); registry();
        r.run(2000, true);
        assert(told() == "13:00 12:03 ");
        fake_dsi::detach();
        rm("bt-phone");
        r.run(60000, false);
        r.k.stop();
        assert(get("phone-ticks.off") != "-");
        clean();
    }
    {   // beside the calls in the cluster, which use up most of what one client may send
        fake_dsi::reset();
        Client c;
        CarCalls calls;
        PhoneLink k;
        assert(calls.attach(c, g_dir + "/cp-", file("shown"), NULL, NULL) && k.attach(c, g_dir, file("bt-phone"), file("mark")));
    }
}

int main() {
    char d[] = "/tmp/link.XXXXXX";
    assert(mkdtemp(d));
    g_dir = d;
    testBoth();
    testStages();
    testNoAnswer();
    testPowerCut();
    testDriver();
    testOthers();
    assert(!rmdir(d));
    printf("test_phone_link OK\n");
    return 0;
}
