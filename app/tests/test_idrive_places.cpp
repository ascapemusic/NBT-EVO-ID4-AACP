// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test of idrive_places.hpp with a made-up program: its functions are found again at other addresses and with other line
// numbers, a changed one is not, the likes of the short ones far away are left out, and the queue's tables are named.
#include <assert.h>
#include <stdlib.h>
#include "../src/idrive_places.hpp"
using namespace nbt::idriveplaces;

static std::vector<uint32_t> g_code;
static const uint32_t kAt = kBase;                        // the file from its start is the first part, as iDrive's
static uint32_t here() { return kAt + (uint32_t)g_code.size() * 4; }
static uint32_t bl(uint32_t from, uint32_t to) { return 0xeb000000u | (((to - from - 8) >> 2) & 0xffffff); }
static void fill(unsigned n, unsigned seed) { srand(seed); for (unsigned i = 0; i < n; ++i) g_code.push_back(0xe0800000u | (rand() & 0xfffff)); }
struct Made { uint32_t at[kPlaces]; };
// moved: how far everything is from where it was; line: a line number in the source; other: the key function was changed
static Made make(const char* path, unsigned moved, unsigned line, bool other) {
    Made m;
    g_code.assign(64 / 4 + 2 * 8, 0);
    fill(100 + moved, 1);
    const uint32_t called = here(); fill(10, 2);
    m.at[kMake] = here(); fill(6, 3); g_code.push_back(bl(here(), called)); fill(10, 4); g_code.push_back(0x00160000u + moved * 4);
    for (int k = kTurn; k <= kLetGo; ++k) { fill(20 + moved, 5); m.at[k] = here(); g_code.push_back(bl(here(), called)); fill(4 + 2 * k, 6 + k); }
    fill(30, 11); m.at[kKey] = here(); fill(200, 12); if (other) g_code[g_code.size() - 50] ^= 0x10; g_code.push_back(bl(here(), m.at[kMake])); fill(26, 13);
    fill(30000, 14);                                      // the likes of the short ones, too far away
    for (int k = kTurn; k <= kLetGo; ++k) { g_code.push_back(bl(here(), called)); fill(4 + 2 * k, 6 + k); }
    fill(70000, 15);                                      // so that the file has more than one piece
    m.at[kPost] = here(); fill(20, 16); g_code.push_back(line < 256 ? 0xe3a02000u | line : 0xe3002000u | (line >> 12) << 16 | (line & 0xfff)); fill(11, 17);
    fill(9, 18); m.at[kThreads] = here(); fill(1, 19); g_code.push_back(0xe59f4000u | (24 * 4 - 12)); fill(22, 20); g_code.push_back(0x00180000u + moved * 4);
    fill(9, 21); m.at[kDispose] = here(); fill(11, 22);
    // a queue's table and, behind it, its thread part's
    const uint32_t type = 0x00170000u + moved * 4;
    fill(5, 23); g_code.push_back(0); g_code.push_back(type); fill(7, 24); g_code.push_back(m.at[kPost]); fill(17, 25);
    g_code.push_back(0xfffffffcu); g_code.push_back(type); fill(2, 26); g_code.push_back(0xffffffe8u); g_code.push_back(type); fill(3, 27);
    const char build[] = "3D1999-1-2J Build 77 - Rev"; const size_t n = g_code.size(); fill(20, 28); memcpy(&g_code[n], build, sizeof build);
    uint8_t* h = reinterpret_cast<uint8_t*>(&g_code[0]);
    const uint32_t size = (uint32_t)g_code.size() * 4, table = 52;
    memcpy(h, "\x7f" "ELF\1\1\1", 7); h[18] = 40; memcpy(h + 28, &table, 4); h[42] = 32; h[44] = 1;
    const uint32_t ph[8] = { 1, 0, kAt, kAt, size, size + 0x100000, 5, 0x1000 };
    memcpy(h + table, ph, sizeof ph);
    FILE* f = fopen(path, "wb"); assert(f && fwrite(&g_code[0], 4, g_code.size(), f) == g_code.size()); fclose(f);
    return m;
}
static std::string text(const Program& p, const Place* places, const Found& f) {
    char path[] = "/tmp/placesoutXXXXXX"; const int fd = mkstemp(path); assert(fd >= 0);
    FILE* o = fdopen(fd, "w+"); report(p, places, f, 0, o); rewind(o);
    std::string s; char b[512]; while (fgets(b, sizeof b, o)) s += b;
    fclose(o); unlink(path); return s;
}
static bool has(const std::string& s, const char* form, unsigned a) { char b[200]; snprintf(b, sizeof b, form, a); return s.find(b) != std::string::npos; }

int main() {
    char path[] = "/tmp/placesXXXXXX"; assert(close(mkstemp(path)) == 0);
    // the version that is known
    const Made m = make(path, 0, 300, false);
    static const uint32_t sizes[kPlaces] = { 18 * 4, 7 * 4, 9 * 4, 11 * 4, 227 * 4, 32 * 4, 25 * 4, 11 * 4 };
    static const char* const names[kPlaces] = { "make", "turn", "touch", "letgo", "key", "post", "threads", "dispose" };
    Place known[kPlaces];
    { Program p; assert(p.open(path));
      for (int k = 0; k < kPlaces; ++k) {
          uint32_t w[kMost / 4]; assert(p.read(m.at[k], w, sizes[k]));
          Place q = { names[k], sizes[k], plainCrc(w, kHead, p.end()), plainCrc(w, sizes[k] / 4, p.end()), crc32((const uint8_t*)w, sizes[k]), k >= kTurn && k <= kLetGo };
          known[k] = q;
      }
      Found f; assert(search(p, known, 0, f));
      for (int k = 0; k < kPlaces; ++k) assert(f.at[k].size() == 1 && f.at[k][0] == m.at[k]);
      const std::string s = text(p, known, f);
      size_t as = 0; for (size_t i = 0; (i = s.find("as known", i)) != std::string::npos; ++i) ++as;
      assert(as == kPlaces && s.find("iDrive: 3D1999-1-2J Build 77 - Rev\n") == 0 && has(s, "list %08x", 0x180000)); }
    // another version: everything elsewhere, another line number (and so another instruction for it)
    { const Made o = make(path, 37, 80, false); Program p; assert(p.open(path)); Found f; assert(search(p, known, 0, f));
      for (int k = 0; k < kPlaces; ++k) assert(o.at[k] != m.at[k] && f.at[k].size() == 1 && f.at[k][0] == o.at[k]);
      const std::string s = text(p, known, f);
      assert(has(s, "make: 1 found\n  %08x size", o.at[kMake]) && has(s, "list %08x", 0x180000 + 37 * 4) && has(s, " 320:%08x", o.at[kMake]));
      const uint32_t table = o.at[kDispose] + (11 + 5 + 2) * 4;
      assert(has(s, "queue table %08x function 7", table) && has(s, "thread table %08x part 24", table + (7 + 1 + 17 + 2 + 2 + 2) * 4)); }
    // a function that was changed: said so, the others are there
    { const Made o = make(path, 5, 300, true); Program p; assert(p.open(path)); Found f; assert(search(p, known, 0, f));
      assert(f.at[kKey].empty() && f.at[kPost].size() == 1 && f.at[kPost][0] == o.at[kPost]);
      const std::string s = text(p, known, f);
      assert(s.find("key: 0 found, some begin like it\n") != std::string::npos && has(s, "  begins like it: %08x", o.at[kKey])); }
    // the list in the program is whole; no such file, no program
    for (int k = 0; k < kPlaces; ++k) assert(kKnown[k].size >= kHead * 4 && kKnown[k].size <= kMost && !(kKnown[k].size & 3));
    { Program p; assert(!p.open("/nowhere")); }
    { FILE* f = fopen(path, "wb"); fputs("no program at all, but a text that is long enough to be read as one", f); fclose(f); Program p; assert(!p.open(path)); }
    unlink(path);
    printf("[PASS] test_idrive_places\n");
    return 0;
}
