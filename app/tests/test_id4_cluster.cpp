// SPDX-License-Identifier: GPL-3.0-only
// Host test of Android Auto's directions in the instrument cluster on iDrive 4: the phone's messages (ch 10) ->
// nbt-aad-nav.state (cluster/nav_state_file.hpp) -> the MOST commands of id4_cluster.cpp, against a stand-in cluster that
// answers like a 6WA (fields 2..6, size of field 5) or a 6WB (handles from 0x17). Checks: off = not one message, both
// layouts' commands, the switch in the menu, clearing at the end of the route, and giving way to iDrive's own route.
#include <assert.h>
#include <pthread.h>
#include <string>
#include <vector>
#include "../src/id4_cluster.cpp"
#include "cluster/nav_state_file.hpp"

static pthread_mutex_t g_tm = PTHREAD_MUTEX_INITIALIZER;
static std::vector<nbt::most::Msg> g_sent;
static nbt::most::TapCb g_tap;
static int g_car = 0;            // 1 = 6WA, 2 = 6WB
static int g_starts = 0;
static void answer(unsigned inst, unsigned fkt, unsigned op, const std::vector<uint8_t>& d) {
    nbt::most::View v;
    memset(&v, 0, sizeof v);
    v.src = 0x0101; v.dst = 0x2058; v.fblock = 0x82; v.inst = (uint8_t)inst; v.fkt = (uint16_t)fkt; v.op = (uint8_t)op;
    v.data = d.empty() ? (const uint8_t*)"" : &d[0]; v.len = d.size();
    g_tap(v, nbt::most::kNormal, NULL);
}
#include "send_rule.hpp"
static SendRule g_rule;
namespace nbt {
DsiClient::DsiClient() {}
namespace most {
Client::Client() {}
bool Client::allowSend(uint8_t fb, uint8_t inst) { return g_rule.block(fb, inst); }
bool Client::allowExact(uint8_t fb, uint8_t inst, uint16_t fkt, uint8_t op, uint16_t lo, uint16_t hi) { return g_rule.one(fb, inst, fkt, op, lo, hi); }
bool Client::setTap(TapCb cb, void*) { g_tap = cb; return true; }
bool Client::start(const char*) { ++g_starts; return true; }
LinkState Client::state() const { return kUp; }
uint16_t Client::selfAddress() const { return 0x2058; }
bool Client::send(const Msg& m) {
    if (!g_rule.lets(m)) return false;
    pthread_mutex_lock(&g_tm); g_sent.push_back(m); pthread_mutex_unlock(&g_tm);
    if (m.fblock == 0x52) return true;                 // the on-board computer's values: no answer
    if (m.fkt == 0 && m.opType == 1) { answer(0, 0, 0xC, std::vector<uint8_t>(4, 0)); return true; }   // findKombi()
    const unsigned h = (unsigned)(m.data[0] << 8 | m.data[1]);
    std::vector<uint8_t> d(m.data.begin(), m.data.begin() + 2);
    if (g_car == 2 && m.inst == 0) {
        if (h < 0x17 || h > 0x35) { answer(0, m.fkt, 9, d); return true; }
        if (m.fkt == 0xC04) { const uint8_t s[] = {0, 221, 0, 158}; d.insert(d.end(), s, s + 4); }
        answer(0, m.fkt, 0xD, d);
    } else if (g_car == 1 && m.inst == 0) {
        if (h > 16) { answer(0, m.fkt, 9, d); return true; }
        if (m.fkt == 0xC04) {
            if (m.data.size() != 2 || (h != 2 && h != 5 && h != 6)) { answer(0, m.fkt, 9, d); return true; }
            const uint8_t s[] = {0, 126, 0, 77}, st[] = {0, 250, 0, 27};
            d.insert(d.end(), h == 2 ? st : s, (h == 2 ? st : s) + 4);
        }
        answer(0, m.fkt, 0xD, d);
    }
    return true;
}
}}
static std::string g_dir;
static void put(const char* name, const std::string& t) {
    FILE* f = fopen((g_dir + "/" + name).c_str(), "w"); assert(f); fputs(t.c_str(), f); fclose(f);
}
static std::vector<nbt::most::Msg> taken() {
    pthread_mutex_lock(&g_tm); std::vector<nbt::most::Msg> v; v.swap(g_sent); pthread_mutex_unlock(&g_tm); return v;
}
static int count(const std::vector<nbt::most::Msg>& v, unsigned fkt, unsigned h, unsigned inst = 0) {
    int n = 0;
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].fblock == 0x82 && v[i].fkt == fkt && v[i].inst == inst && v[i].data.size() > 1 && (unsigned)(v[i].data[0] << 8 | v[i].data[1]) == h) ++n;
    return n;
}
static std::string lastText(const std::vector<nbt::most::Msg>& v, unsigned h) {   // printable part
    std::string s = "?";
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].fblock == 0x82 && v[i].fkt == 0x210 && v[i].inst == 0 && (unsigned)(v[i].data[0] << 8 | v[i].data[1]) == h) {
            s.clear();
            for (size_t k = 3; k < v[i].data.size(); ++k) if (v[i].data[k] >= 0x20) s += (char)v[i].data[k];
        }
    return s;
}
static void vint(std::string& o, unsigned n, unsigned long long v) {
    o += (char)(n << 3);
    while (v > 127) { o += (char)(v & 127 | 128); v >>= 7; }
    o += (char)v;
}
static void sub(std::string& o, unsigned n, const std::string& s) { o += (char)(n << 3 | 2); o += (char)s.size(); o += s; }
static void nav(uint16_t id, const std::string& b) { nbt::navfile::nav_status(id, (const uint8_t*)b.data(), b.size()); }
static int count52(const std::vector<nbt::most::Msg>& v, unsigned fkt, const uint8_t* d, size_t n) {   // FBlock 52
    int c = 0;
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].fblock == 0x52 && v[i].fkt == fkt && v[i].opType == 0xC && v[i].data.size() == n && !memcmp(&v[i].data[0], d, n)) ++c;
    return c;
}
static void clockIs(int hour, int minute, int second) {   // the cluster's own clock, E0 515
    const uint8_t d[] = {0, 0, 0, (uint8_t)hour, (uint8_t)minute, (uint8_t)second};
    nbt::most::View v;
    memset(&v, 0, sizeof v);
    v.src = 0x0101; v.fblock = 0xE0; v.fkt = 0x515; v.op = 0xC; v.data = d; v.len = sizeof d;
    g_tap(v, nbt::most::kNormal, NULL);
}
static void step(int type, const char* road) {
    std::string man, rd, st, m;
    vint(man, 1, type); sub(rd, 1, road); sub(st, 1, man); sub(st, 2, rd); sub(m, 1, st);
    nav(0x8006, m);
}
static void stepNoRoad(int type) { std::string man, st, m; vint(man, 1, type); sub(st, 1, man); sub(m, 1, st); nav(0x8006, m); }
static void dist(int metres, int dest = 0, int secs = 0) {
    std::string d, sd, m;
    vint(d, 1, metres); sub(d, 2, "0"); vint(d, 3, 1); sub(sd, 1, d); sub(m, 1, sd);
    if (dest) { std::string g, a; vint(g, 1, dest); sub(a, 1, g); sub(a, 2, "12:00"); vint(a, 3, secs); sub(m, 2, a); }
    nav(0x8007, m);
}
static void status(int s) { std::string m; vint(m, 1, s); nav(0x8003, m); }
static void* run(void*) { char a[] = "x", b[] = "--id4-cluster"; char* v[] = {a, b}; nbt::runId4ClusterCommand(2, v); return 0; }

int main() {
    char t[] = "/tmp/id4clusterXXXXXX";
    assert(mkdtemp(t)); g_dir = t;
    setenv("NBT_CLUSTER_DIR", t, 1); setenv("NBT_CLUSTER_RAM", t, 1);
    assert(!*nbt::navfile::file());                    // not asked for: nothing written
    setenv("NBT_NAV_STATE", (g_dir + "/nbt-aad-nav.state").c_str(), 1);
    char s[60]; snprintf(s, sizeof s, "connected %d 1 0 0 0\n", (int)getpid()); put("nbt-aad-state", s);
    Nav n; status(1); assert(readNav(n) && n.type < 0);   // a route without a turn so far: no arrow, not straight on
    step(8, "Long Street Name"); dist(420);
    assert(readNav(n) && !n.destAt && n.status == 1 && n.type == 8 && n.dist == 420 && n.road == "Long Street Name" && n.distText == "420");
    step(7, "A"); assert(readNav(n) && n.type == 7 && n.road == "A");   // a shorter file leaves nothing of the longer one
    stepNoRoad(9); assert(readNav(n) && n.type == 9 && n.road.empty());       // a step without a street: not the last one's
    // the route is over: the next one begins without the last arrow and street
    status(2); status(1); assert(readNav(n) && n.status == 1 && n.type < 0 && n.road.empty());
    status(1); step(8, "Long Street Name"); dist(420);
    step(8, "Main St");
    // CarPlay's file: a roundabout's exit number; a turn the phone has not sent yet draws nothing
    {
        FILE* f = fopen((g_dir + "/nbt-aad-nav.state").c_str(), "r"); char keep[900]; const size_t k = fread(keep, 1, sizeof keep, f); fclose(f);
        put("nbt-aad-nav.state", "seq=1\nstatus=1\ntype=34\nangle=0\nhas_angle=0\ndist_m=90\nexits=\nexit=3\n");
        assert(readNav(n) && n.type == 34 && !n.hasAngle && n.exit == 3);
        put("nbt-aad-nav.state", "seq=2\nstatus=1\ntype=-1\ndist_m=90\nexit=0\n"); assert(readNav(n) && n.type == -1 && !n.exit);
        put("nbt-aad-nav.state", "seq=3\nstatus=1\ntype=32\nangle=2000000000\nhas_angle=1\n"); assert(readNav(n) && n.type == 32 && !n.hasAngle && !n.angle);
        put("nbt-aad-nav.state", std::string(keep, k));
    }
    // both phones guide: the directions are those of the phone on the screen. In a CarPlay session nbt-aad's file is Waze's card
    {
        FILE* f = fopen((g_dir + "/nbt-aad-nav.state").c_str(), "r"); char keep[900]; const size_t k = fread(keep, 1, sizeof keep, f); fclose(f);
        put("nbt-aad-nav.state", "seq=1\nstatus=1\ntype=8\ndist_m=90\nroad=Android\n");
        put("nbt-carplay-nav.state", "seq=1\nstatus=1\ntype=7\ndist_m=70\nroad=iPhone\n");
        put("nbt-aad-state", "connected 1 1 00012 0 0 aa\n"); assert(readNav(n) && n.road == "Android");
        put("nbt-aad-state", "connected 1 1 00012 0 0 carplay\n"); assert(readNav(n) && n.road == "iPhone");
        put("nbt-carplay-nav.state", "seq=2\nstatus=2\n"); assert(readNav(n) && n.road == "Android" && n.status == 1);
        put("nbt-aad-nav.state", "seq=2\nstatus=0\nsrc=screen\n"); assert(readNav(n) && n.status == 2);
        unlink((g_dir + "/nbt-aad-nav.state").c_str()); assert(readNav(n) && n.status == 2);
        put("nbt-aad-state", "connected 1 1 00012 0 0 aa\n"); assert(!readNav(n));
        unlink((g_dir + "/nbt-carplay-nav.state").c_str());
        put("nbt-aad-state", s); put("nbt-aad-nav.state", std::string(keep, k));
    }
    // off: not one message, no MOST client
    g_car = 1;
    pthread_t th; pthread_create(&th, NULL, run, NULL);
    sleep(3); assert(!g_starts && taken().empty());
    // 6WA: fields 2 street, 3 distance, 4 unit, 5 picture; type 0; UTF-16
    put("cluster.type", "6wa\n"); sleep(4); dist(380);
    sleep(1);
    std::vector<nbt::most::Msg> v = taken();
    assert(g_starts == 1 && count(v, 0x21D, 5) >= 1 && count(v, 0x204, 2) && lastText(v, 2) == "Main St" && lastText(v, 4) == "m");
    assert(lastText(v, 3) == "400" && count(v, 0x204, 1) == 1);   // the panel on
    for (size_t i = 0; i < v.size(); ++i) {
        assert(v[i].txType == 0 && v[i].dst == 0x0101 && v[i].fblock == 0x82 && v[i].inst == 0);
        if (v[i].fkt == 0 || v[i].fkt == 0xC04) continue;   // only questions
        assert(v[i].opType == 6);
        assert((v[i].data[0] << 8 | v[i].data[1]) <= 6);
        if (v[i].fkt == 0x21D) for (size_t k = 6; k + 3 < v[i].data.size(); k += 4) {   // inside the 126 x 77 picture
            const int x = (int16_t)(v[i].data[k] << 8 | v[i].data[k + 1]), y = (int16_t)(v[i].data[k + 2] << 8 | v[i].data[k + 3]);
            assert(x >= 0 && x < 126 && y >= 0 && y < 77);
        }
    }
    // the seconds age from the phone's message on, not below 0; the arrival stays while the phone says nothing new
    assert(leftMs(600, 1000, 61000) == 540000 && leftMs(600, 0, 61000) == 600000 && !leftMs(30, 1000, 61000) && leftMs(30, 9000, 1000) == 30000);
    for (int i = 0; i < 580; ++i) assert(arrivalMinute(23 * 60 + 55, 5000, 20000 + i * 1000, leftMs(600, 20000, 20000 + i * 1000)) == 5);
    assert(arrivalMinute(23 * 60 + 55, 5000, 20000 + 660000, leftMs(600, 20000, 20000 + 660000)) == 6);   // time is up: it moves on
    // arrival time and distance: only once the car's clock is known; 22:30:20 and 5400 s = 0:00
    dist(370, 44000, 5400); sleep(3); v = taken();
    for (size_t i = 0; i < v.size(); ++i) assert(v[i].fblock == 0x82);
    clockIs(22, 30, 20); sleep(3); v = taken();
    {
        const uint8_t a[] = {0, 0, 0xAB, 0xE0, 2, 0, 0, 0, 2}, b[] = {0, 2, 0, 0, 0xAB, 0xE0, 0, 0, 0xAB, 0xE0, 0, 90, 0};
        assert(count52(v, 0xD10, a, sizeof a) >= 1 && count52(v, 0x467, b, sizeof b) >= 1);
        assert(readNav(n) && n.destAt > 0 && nowMs() - n.destAt >= 5500 && nowMs() - n.destAt < 9000);
    }
    // the speed limit: red disc, white disc on it, dark number, white again; dim before it changes; the menu's switch
    {
        struct T { static std::string colours(const std::vector<nbt::most::Msg>& v) {   // of each picture with a sign
            std::string o; for (size_t i = 0; i < v.size(); ++i) if (v[i].fkt == 0x21B && v[i].data.size() == 3) o += (char)('0' + v[i].data[2]); return o; } };
        std::string c; int inside = 0;
        for (int i = 0; i < 6; ++i) {
            put("nbt-aad-speedlimit", "limit=50\n"); usleep(500000);
            v = taken(); c += T::colours(v);
            for (size_t k = 0; k < v.size(); ++k) if (v[k].fkt == 0x21D) for (size_t j = 6; j + 3 < v[k].data.size(); j += 4) {
                const int x = (int16_t)(v[k].data[j] << 8 | v[k].data[j + 1]), y = (int16_t)(v[k].data[j + 2] << 8 | v[k].data[j + 3]);
                assert(x >= 0 && x < 126 && y >= 0 && y < 77); ++inside;
            }
        }
        assert(inside > 50 && c == "4314424314");                     // dim: 4 | 3 1 4; whole: 4 | 2 4 3 1 4
        put("speed-limit.off", "off\n"); c = "";                          // dim, then only the arrow; no sign while it is off
        for (int i = 0; i < 4; ++i) { put("nbt-aad-speedlimit", "limit=70\n"); usleep(500000); c += T::colours(taken()); }
        assert(c == "43144");
        unlink((g_dir + "/speed-limit.off").c_str()); unlink((g_dir + "/nbt-aad-speedlimit").c_str()); usleep(1500000); taken();
    }
    // a long name comes in parts of whole words, 3 s each
    step(8, "towards Long Street Name Of A Very Long Road In The City"); sleep(1);
    v = taken(); { const std::string a = lastText(v, 2); assert(!a.compare(0, 11, "Long Street")); sleep(4); v = taken();
                   assert(lastText(v, 2) != "?" && lastText(v, 2) != a); }
    step(8, "Main St"); dist(380); sleep(1); taken();
    // the menu: 6WB. The old picture is cleared, then the 6WB handles; also to the HUD (82/02)
    g_car = 2; put("cluster.type", "6wb\n"); sleep(5); dist(370); sleep(2);
    v = taken();
    assert(count(v, 0x220, 5) && count(v, 0x204, 1) == 1 && count(v, 0x21D, 0x1F) && count(v, 0x21D, 0x1F, 2) && count(v, 0x204, 0x17) &&
           lastText(v, 0x1A) == "Main St" && lastText(v, 0x1B) == "350" && lastText(v, 0x1C) == "m" && count(v, 0x227, 0x35));
    // a route in iDrive: handed over, nothing more of ours
    for (int i = 0; i < 6; ++i) { std::vector<uint8_t> d; d.push_back(0); d.push_back(0x25); answer(0, 0xC06, 0xD, d); }
    sleep(1); taken(); dist(200); sleep(2);
    assert(taken().empty());
    g_bmwUntil = 0; dist(190); sleep(2);
    v = taken(); assert(count(v, 0x21D, 0x1F));         // shown again after it
    // the same by iDrive's own word: it draws nothing for minutes and has the display all the time (discussion 53)
    {
        char r[40]; snprintf(r, sizeof r, "route 1 %-10d\n", (int)getpid());
        put("nbt-aad-bmwroute", r); sleep(1); taken(); dist(180); sleep(1);
        assert(taken().empty());                                          // iDrive's 3 s to draw over what is ours
        sleep(2); v = taken(); assert(count(v, 0x220, 0x1F) && count(v, 0x204, 0x17) && lastText(v, 0x1A) == "");   // it drew nothing: ours goes
        g_bmwUntil = 0; dist(170); sleep(3); assert(taken().empty());
        r[6] = '0'; put("nbt-aad-bmwroute", r); dist(160); sleep(1);
        v = taken(); assert(count(v, 0x21D, 0x1F) && lastText(v, 0x1A) == "Main St");   // its route is over: the phone's is back
        // it starts and iDrive draws at once: nothing of ours is sent any more, not even the clearing
        r[6] = '1'; put("nbt-aad-bmwroute", r);
        for (int i = 0; i < 6; ++i) { std::vector<uint8_t> d; d.push_back(0); d.push_back(0x25); answer(0, 0xC06, 0xD, d); }
        sleep(1); taken(); dist(150); sleep(4); assert(taken().empty());
        // what an iDrive that is gone left behind does not count, nor does nonsense
        g_bmwUntil = 0; put("nbt-aad-bmwroute", "route 1 2147480000\n"); dist(140); sleep(1); v = taken(); assert(count(v, 0x21D, 0x1F));
        put("nbt-aad-bmwroute", "route\n"); dist(40); sleep(1); assert(!taken().empty());
        unlink((g_dir + "/nbt-aad-bmwroute").c_str()); dist(190); sleep(1); taken();
    }
    // the end of the route: cleared and hidden
    status(2); sleep(1);
    v = taken(); assert(count(v, 0x220, 0x1F) && count(v, 0x204, 0x17) && lastText(v, 0x1A) == "");
    // the phone goes while guiding: cleared
    status(1); dist(150); sleep(1); taken();
    nbt::navfile::ended(); put("nbt-aad-state", "idle 1 0 0 0 0\n"); sleep(1);
    v = taken(); assert(count(v, 0x220, 0x1F));
    // off in the menu: cleared, then silent
    put("nbt-aad-state", s); status(1); step(7, "X"); dist(90); sleep(1); taken();
    unlink((g_dir + "/cluster.type").c_str()); sleep(4);
    v = taken(); assert(count(v, 0x220, 0x1F));
    dist(80); sleep(1); assert(taken().empty());
    // automatic: each kind found by itself and kept; a file that says nothing is off
    put("cluster.type", "nonsense\n"); sleep(3); assert(taken().empty());
    g_car = 1; put("cluster.type", "auto\n"); sleep(6); dist(70); sleep(1);
    v = taken(); assert(count(v, 0x21D, 5) + count(v, 0x21D, 6) && lastText(v, 2) == "X");
    { char b[20] = ""; FILE* f = fopen((g_dir + "/cluster.auto").c_str(), "r"); assert(f && fgets(b, sizeof b, f)); fclose(f); assert(!strcmp(b, "6wa ic\n")); }
    unlink((g_dir + "/cluster.type").c_str()); sleep(3); taken();
    g_car = 2; put("cluster.type", "auto\n"); sleep(6); dist(60); sleep(1);
    v = taken(); assert(count(v, 0x21D, 0x1F) && lastText(v, 0x1A) == "X");
    printf("[PASS] test_id4_cluster\n");
    fflush(stdout);
    _exit(0);
}
