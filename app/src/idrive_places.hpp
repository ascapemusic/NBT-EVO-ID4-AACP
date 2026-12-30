// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// `nbt-aad --idrive-places [FILE]`: where an iDrive software has the places that the key hold needs
// (rhmiapp_id4/idrive_key_hold.hpp knows them for one version only, by their addresses). It reads iDrive's program file and
// prints addresses, sizes and checksums, never the program's own bytes. Nothing is changed, and iDrive itself is not touched:
// its memory is not read either. "Save logs" asks for it (aa.sh idrive-places).
//
// How: another version has the same functions at other addresses. So each instruction is compared without what an address or a
// line number of the source makes different (plain()), and a function is known again by the CRC of its instructions. A
// function that was changed is only "not found": then there is nothing to go by, and the key hold stays out.
#ifndef NBT_IDRIVE_PLACES_HPP
#define NBT_IDRIVE_PLACES_HPP

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <string>
#include <utility>
#include <vector>

namespace nbt {
namespace idriveplaces {

// `head`: the CRC of the first kHead instructions, `crc`: of all, both of plain() words. `known`: the plain CRC-32 of the bytes
// in the version the key hold knows, as in its list.
struct Place { const char* name; uint32_t size, head, crc, known; bool near; };
enum { kHead = 5, kBase = 0x100000, kMost = 0x400, kNear = 0x8000, kShown = 12 };
enum Which { kMake, kTurn, kTouch, kLetGo, kKey, kPost, kThreads, kDispose, kPlaces };

inline uint32_t crcStep(uint32_t c, const uint8_t* p, size_t n) {
    static uint32_t t[256];
    if (!t[1]) for (uint32_t i = 0; i < 256; ++i) { uint32_t v = i; for (int k = 0; k < 8; ++k) v = v & 1 ? v >> 1 ^ 0xedb88320u : v >> 1; t[i] = v; }
    while (n--) c = t[(c ^ *p++) & 255] ^ c >> 8;
    return c;
}
inline uint32_t crc32(const uint8_t* p, size_t n) { return ~crcStep(0xffffffffu, p, n); }

// An ARM instruction without its addresses. `end`: the first address behind the program.
inline uint32_t plain(uint32_t w, uint32_t end) {
    if (w >= kBase && w < end) return 0;                                               // an address kept between the instructions
    if ((w & 0x0e000000u) == 0x0a000000u) return w & 0xff000000u;                      // b, bl
    if ((w & 0x0fef0000u) == 0x03a00000u || (w & 0x0ff00000u) == 0x03000000u)          // mov, movw with a number: line numbers
        return (w & 0xf000f000u) | 0x03000000u;
    return w;
}
inline uint32_t plainCrc(const uint32_t* w, size_t words, uint32_t end) {
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < words; ++i) { const uint32_t v = plain(w[i], end); c = crcStep(c, reinterpret_cast<const uint8_t*>(&v), 4); }
    return ~c;
}

class Program {   // an ELF file for 32-bit ARM, read in pieces
public:
    struct Part { uint32_t at, offset, size; bool code; };
    Program() : fd_(-1), end_(0) {}
    ~Program() { if (fd_ >= 0) close(fd_); }
    bool open(const char* path) {
        uint8_t h[52];
        fd_ = ::open(path, O_RDONLY);
        if (fd_ < 0 || !raw(0, h, sizeof h) || memcmp(h, "\x7f" "ELF\1\1", 6) || (h[18] | h[19] << 8) != 40) return false;
        uint32_t table;
        memcpy(&table, h + 28, 4);
        const unsigned size = h[42] | h[43] << 8, n = h[44] | h[45] << 8;
        if (size != 32 || n > 32) return false;
        for (unsigned i = 0; i < n; ++i) {
            uint32_t p[8];
            if (!raw(table + i * 32, p, sizeof p)) return false;
            if (p[0] != 1 || !p[4]) continue;
            Part a = { p[2], p[1], p[4], (p[6] & 1) != 0 };
            if ((a.at | a.offset) & 3) return false;
            parts.push_back(a);
            if (p[2] + p[5] > end_) end_ = p[2] + p[5];
        }
        return !parts.empty();
    }
    bool raw(uint32_t offset, void* to, size_t n) const { return lseek(fd_, (off_t)offset, SEEK_SET) == (off_t)offset && ::read(fd_, to, n) == (ssize_t)n; }
    bool read(uint32_t at, void* to, size_t n) const {
        for (size_t i = 0; i < parts.size(); ++i)
            if (at >= parts[i].at && at - parts[i].at <= parts[i].size && n <= parts[i].size - (at - parts[i].at)) return raw(parts[i].offset + (at - parts[i].at), to, n);
        return false;
    }
    uint32_t end() const { return end_; }
    std::vector<Part> parts;
private:
    Program(const Program&);
    Program& operator=(const Program&);
    int fd_;
    uint32_t end_;
};

struct Found {
    std::vector<uint32_t> at[kPlaces];      // each function's addresses
    std::vector<uint32_t> heads[kPlaces];   // only its first instructions are the same
    std::string build;                      // "3D1507-...", as the program names itself
    bool ok;                                // all of the file was read
};

// The file from its start to its end once, `each` for every piece: (address of the first word, words, how many of them start here)
template <class Each> bool pieces(const Program& p, bool codeOnly, unsigned pauseUs, Each& each) {
    enum { kPiece = 256 * 1024 };
    std::vector<uint32_t> b((kPiece + kMost) / 4);
    for (size_t i = 0; i < p.parts.size(); ++i) {
        const Program::Part& a = p.parts[i];
        if (codeOnly && !a.code) continue;
        for (uint32_t o = 0; o + 4 <= a.size; o += kPiece) {
            const uint32_t left = a.size - o, n = (left < kPiece + kMost ? left : (uint32_t)(kPiece + kMost)) & ~3u;
            if (!p.raw(a.offset + o, &b[0], n)) return false;
            each(a.at + o, &b[0], n / 4, (n < kPiece ? n : (uint32_t)kPiece) / 4);
            if (pauseUs) usleep(pauseUs);   // CarPlay may be running
        }
    }
    return true;
}

struct Functions {
    const Place* places; uint32_t end; Found* found;
    void operator()(uint32_t at, const uint32_t* w, size_t words, size_t starts) {
        std::vector<uint32_t> v(words);
        for (size_t i = 0; i < words; ++i) v[i] = plain(w[i], end);
        for (size_t i = 0; i < starts; ++i) {
            if (i + kHead > words) break;
            const uint32_t head = crc32(reinterpret_cast<const uint8_t*>(&v[i]), kHead * 4);
            for (unsigned k = 0; k < kPlaces; ++k) {
                if (head != places[k].head) continue;
                const size_t n = places[k].size / 4;
                const bool all = i + n <= words && crc32(reinterpret_cast<const uint8_t*>(&v[i]), n * 4) == places[k].crc;
                std::vector<uint32_t>& to = all ? found->at[k] : found->heads[k];
                if (to.size() < 4096) to.push_back(at + (uint32_t)i * 4);
            }
        }
        const char* t = reinterpret_cast<const char*>(w);
        const size_t n = words * 4;
        for (size_t i = 0; found->build.empty() && i + 60 < n; ++i) {
            if (t[i] != '3' || memcmp(t + i, "3D1", 3) || !memchr(t + i, 'B', 40)) continue;
            size_t k = 0;
            while (k < 60 && t[i + k] >= ' ' && t[i + k] < 127) ++k;
            const std::string s(t + i, k);
            if (s.find("Build ") != std::string::npos) found->build = s;
        }
    }
};

struct Words {   // where one of these words stands
    std::vector<uint32_t> what; std::vector<std::pair<uint32_t, uint32_t> > at;   // the place, the word
    void operator()(uint32_t from, const uint32_t* w, size_t, size_t starts) {
        for (size_t i = 0; i < starts; ++i)
            for (size_t k = 0; k < what.size(); ++k)
                if (w[i] == what[k] && at.size() < 256) at.push_back(std::make_pair(from + (uint32_t)i * 4, w[i]));
    }
};

inline uint32_t target(uint32_t at, uint32_t w) {   // of a bl, 0 = none
    if ((w & 0x0f000000u) != 0x0b000000u) return 0;
    return at + 8 + ((uint32_t)((int32_t)(w << 8) >> 6));
}

inline bool search(const Program& p, const Place* places, unsigned pauseUs, Found& found) {
    Functions f;
    f.places = places; f.end = p.end(); f.found = &found;
    found.ok = pieces(p, true, pauseUs, f);
    // The key function is one of a kind. The one that makes the event is one it calls, the short ones are pieces of a big function
    // beside it; both have many likes elsewhere, which only count when there is no key function to go by.
    if (found.at[kKey].size() != 1) return found.ok;
    const uint32_t key = found.at[kKey][0];
    std::vector<uint32_t> w(places[kKey].size / 4);
    if (!p.read(key, &w[0], w.size() * 4)) return found.ok;
    for (unsigned k = 0; k < kPlaces; ++k) {
        std::vector<uint32_t> keep;
        for (size_t i = 0; i < found.at[k].size(); ++i) {
            const uint32_t a = found.at[k][i];
            bool take = k != kMake && (!places[k].near || (a > key ? a - key : key - a) < kNear);
            for (size_t n = 0; k == kMake && n < w.size() && !take; ++n) take = target(key + (uint32_t)n * 4, w[n]) == a;
            if (take) keep.push_back(a);
        }
        if (k != kMake || !keep.empty()) found.at[k].swap(keep);
    }
    return found.ok;
}

inline void report(const Program& p, const Place* places, const Found& found, unsigned pauseUs, FILE* out) {
    fprintf(out, "iDrive: %s\n", found.build.empty() ? "does not name its build" : found.build.c_str());
    for (unsigned k = 0; k < kPlaces; ++k) {
        const std::vector<uint32_t>& at = found.at[k];
        fprintf(out, "%s: %u found%s\n", places[k].name, (unsigned)at.size(), at.empty() && !found.heads[k].empty() ? ", some begin like it" : "");
        for (size_t i = 0; i < at.size() && i < (k == kDispose ? 3u : 40u); ++i) {
            uint32_t w[kMost / 4];
            if (!p.read(at[i], w, places[k].size)) continue;
            const uint32_t crc = crc32(reinterpret_cast<const uint8_t*>(w), places[k].size);
            fprintf(out, "  %08x size %x crc %08x%s", (unsigned)at[i], (unsigned)places[k].size, (unsigned)crc, crc == places[k].known ? " as known" : "");
            if (places[k].near || k == kKey) {      // which functions it calls: tells it from its likes
                fprintf(out, " calls");
                for (size_t n = 0, said = 0; n < places[k].size / 4 && said < 24; ++n)
                    if (const uint32_t t = target(at[i] + (uint32_t)n * 4, w[n])) { fprintf(out, " %x:%08x", (unsigned)n * 4, (unsigned)t); ++said; }
            }
            // the list of threads: what the second instruction loads (ldr r4, [pc, #n])
            if (k == kThreads && (w[1] & 0x0fff0000u) == 0x059f0000u) {
                const uint32_t from = 4 + 8 + (w[1] & 0xfff);
                if (from + 4 <= places[k].size) fprintf(out, " list %08x", (unsigned)w[from / 4]);
            }
            fprintf(out, "\n");
        }
        if (at.empty()) for (size_t i = 0; i < found.heads[k].size() && i < kShown && !places[k].near; ++i) fprintf(out, "  begins like it: %08x\n", (unsigned)found.heads[k][i]);
    }
    // The queues' virtual tables: function 7 is the queue's; behind them the table of their thread part (its offset, a type,
    // functions). Tables without such a part are not queues of a thread.
    Words w;
    w.what = found.at[kPost];
    if (w.what.empty() || w.what.size() > 16 || !pieces(p, false, pauseUs, w)) w.at.clear();
    for (size_t n = 0; n < w.at.size(); ++n) {
        const uint32_t table = w.at[n].first - 7 * 4;
        uint32_t t[66], count = 0;
        while (count < 66 && p.read(table - 8 + count * 4, &t[count], 4)) ++count;
        for (uint32_t k = 10; k + 1 < count && t[0] == 0 && t[1]; ++k)
            if (t[k] >= 0xffffff00u && t[k + 1] == t[1] && t[k] != 0xfffffffcu) {
                fprintf(out, "queue table %08x function 7 %08x thread table %08x part %u\n", (unsigned)table, (unsigned)w.at[n].second,
                        (unsigned)(table + k * 4), (unsigned)(0u - t[k]));
                break;
            }
    }
    if (!found.ok) fprintf(out, "not all of the file could be read\n");
}

// The key hold's list (kCode there), without addresses. From NBTevo_D15252I.
#include "idrive_places_known.hpp"

inline int run(int argc, char** argv) {
    static const char* const kFiles[] = { "/opt/hmi/bin/HmiMain3D", "/opt/hmi/ID4/bin/HmiMain3D" };
    if (nice(10) == -1) printf("not at a lower priority\n");
    for (unsigned i = 0; i < (argc > 2 ? 1u : 2u); ++i) {
        Program p;
        const char* path = argc > 2 ? argv[2] : kFiles[i];
        if (!p.open(path)) continue;
        Found found;
        search(p, kKnown, 2000, found);
        report(p, kKnown, found, 2000, stdout);
        return 0;
    }
    printf("iDrive's program was not found\n");
    return 1;
}

}  // namespace idriveplaces
}  // namespace nbt
#endif
