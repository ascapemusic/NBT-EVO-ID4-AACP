// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test of src/log_keep.hpp: only our logs are kept, new parts are added, a log that starts again goes on in the same
// file, sizes stay within the limits, the last two starts of the head unit stay, nothing is written on a full disk.
#include "../src/log_keep.hpp"
#include <assert.h>
#include <stdlib.h>
#include <fstream>
#include <iterator>

static std::string g_t;
static std::string get(const std::string& p) {
    std::ifstream f((g_t + p).c_str(), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static void put(const std::string& p, const std::string& s, bool add = false) {
    std::ofstream f((g_t + p).c_str(), add ? std::ios::app : std::ios::trunc);
    f << s;
}
static bool there(const std::string& p) { struct stat st; return stat((g_t + p).c_str(), &st) == 0; }

int main() {
    using nbt::logkeep::Keeper;
    using nbt::logkeep::wantedName;
    assert(wantedName("nbt-aad.log") && wantedName("nbt-aad-id4-bt.log"));
    assert(!wantedName("nbt-aad-id4-ap.cfg") && !wantedName("nbt-aad-id4-cp.cfg") && !wantedName("ap.bak") && !wantedName("other.log"));
    assert(!wantedName("nbt-.log") && !wantedName("nbt-aad-car") && !wantedName("nbt-a b.log"));

    char dir[] = "/tmp/test_log_keep.XXXXXX";
    assert(mkdtemp(dir));
    g_t = dir;
    mkdir((g_t + "/ram").c_str(), 0700);
    const std::string ram = g_t + "/ram", disk = g_t + "/logs", mark = ram + "/kept";
    put("/ram/nbt-aad.log", "one\n");
    put("/ram/nbt-aad-id4-ap.cfg", "password\n");
    {
        Keeper k(ram.c_str(), disk.c_str(), mark.c_str(), 1000, 5000, 0);
        assert(k.begin() && k.tick());
        assert(get("/logs/now/nbt-aad.log") == "one\n" && !there("/logs/now/nbt-aad-id4-ap.cfg"));
        put("/ram/nbt-aad.log", "two\n", true);
        assert(k.tick() && k.tick() && get("/logs/now/nbt-aad.log") == "one\ntwo\n");
        put("/ram/nbt-aad.log", "new\n");                         // started again
        assert(k.tick() && get("/logs/now/nbt-aad.log") == "one\ntwo\nnew\n");
        // a lot: the start stays, the end too, in between is dropped
        for (int i = 0; i < 600; ++i) {
            char b[32];
            snprintf(b, sizeof b, "line %03d......\n", i);
            put("/ram/nbt-aad.log", b, true);
            if (i % 7 == 0) assert(k.tick());
        }
        assert(k.tick());
        const std::string first = get("/logs/now/nbt-aad.log"), a = get("/logs/now/nbt-aad.log.a"), b = get("/logs/now/nbt-aad.log.b");
        assert(first.compare(0, 8, "one\ntwo\n") == 0 && first.size() <= 1000 && a.size() <= 1000 && b.size() <= 1000);
        assert((a + b).find("line 599") != std::string::npos && (a + b).find("line 560") != std::string::npos);
        // far more than fits in one go: its end
        put("/ram/nbt-carplay.log", std::string(20000, 'x') + "the end\n");
        assert(k.tick());
        assert((get("/logs/now/nbt-carplay.log") + get("/logs/now/nbt-carplay.log.a") + get("/logs/now/nbt-carplay.log.b")).find("the end") != std::string::npos);
        // all together
        for (char c = 'a'; c < 'k'; ++c) put(std::string("/ram/nbt-more-") + c + ".log", std::string(900, c));
        assert(k.tick());
        long all = 0;
        DIR* d = opendir((disk + "/now").c_str());
        while (struct dirent* e = readdir(d)) { struct stat st; if (stat((disk + "/now/" + e->d_name).c_str(), &st) == 0 && S_ISREG(st.st_mode)) all += st.st_size; }
        closedir(d);
        assert(all <= 5000);
    }
    {   // the program started again, the head unit did not: the same folder
        Keeper k(ram.c_str(), disk.c_str(), mark.c_str(), 1000, 5000, 0);
        assert(k.begin() && !there("/logs/1"));
    }
    for (int i = 1; i <= 4; ++i) {   // the head unit started again: memory is empty
        assert(system(("rm -rf '" + ram + "' && mkdir '" + ram + "'").c_str()) == 0);
        char b[16];
        snprintf(b, sizeof b, "start %d\n", i);
        put("/ram/nbt-aad.log", b);
        Keeper k(ram.c_str(), disk.c_str(), mark.c_str(), 1000, 5000, 0);
        assert(k.begin() && k.tick() && get("/logs/now/nbt-aad.log") == b);
    }
    assert(get("/logs/1/nbt-aad.log") == "start 3\n" && get("/logs/2/nbt-aad.log") == "start 2\n" && !there("/logs/3") && !there("/logs/2/nbt-aad.log.a"));
    {
        Keeper k(ram.c_str(), disk.c_str(), mark.c_str(), 1000, 5000, ~0ULL);   // never that much free
        put("/ram/nbt-aad.log", "more\n", true);
        assert(k.begin() && !k.tick() && get("/logs/now/nbt-aad.log") == "start 4\n");
    }
    {   // the limit for all is reached: the end of the one that goes on is kept all the same
        assert(system(("rm -rf '" + ram + "' && mkdir '" + ram + "'").c_str()) == 0);
        put("/ram/nbt-aad.log", "start\n");
        put("/ram/nbt-other.log", std::string(900, 'o'));
        Keeper k(ram.c_str(), disk.c_str(), mark.c_str(), 1000, 2500, 0);
        assert(k.begin() && k.tick());
        for (int i = 0; i < 900; ++i) {
            char b[32];
            snprintf(b, sizeof b, "line %03d......\n", i);
            put("/ram/nbt-aad.log", b, true);
            if (i % 7 == 0) assert(k.tick());
        }
        assert(k.tick());
        const std::string f = get("/logs/now/nbt-aad.log"), a = get("/logs/now/nbt-aad.log.a"), b = get("/logs/now/nbt-aad.log.b");
        assert(f.compare(0, 6, "start\n") == 0 && (a + b).find("line 899") != std::string::npos);
        assert(f.size() + a.size() + b.size() + get("/logs/now/nbt-other.log").size() <= 2500);
    }
    assert(system(("rm -rf '" + g_t + "'").c_str()) == 0);
    puts("test_log_keep: OK");
    return 0;
}
