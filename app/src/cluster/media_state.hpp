// SPDX-License-Identifier: GPL-3.0-only
// What Android Auto plays (channel 12), into /dev/shmem/nbt-aad-media.state for the instrument cluster: the same lines as
// nbt-carplay's media.state (cp_iap2.c np_write).
//   0x8001 {1 state: 1 stopped, 2 playing, 3 paused; 2 source; 3 position in s}   about once a second
//   0x8003 {1 title, 2 artist, 3 album, 4 cover, 6 length in s}
// Never into the log: what somebody listens to is theirs.
#ifndef NBT_CLUSTER_MEDIA_STATE_HPP
#define NBT_CLUSTER_MEDIA_STATE_HPP
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "cluster/nav_state_file.hpp"
namespace nbt {
namespace mediafile {

struct State {
    int state;
    long long position, duration;
    std::string title, artist;
    State() : state(0), position(-1), duration(-1) {}
};
inline State& now() { static State s; return s; }

inline const char* file() { const char* f = getenv("NBT_MEDIA_STATE"); return f && *f ? f : "/dev/shmem/nbt-aad-media.state"; }

inline std::string text(const uint8_t* b, size_t len, unsigned field) {
    const uint8_t* d = 0;
    size_t n = 0;
    if (navfile::pb_field(b, len, field, 0, &d, &n) != 2 || !d) return "";
    if (n > 200) for (n = 200; n && (d[n] & 0xC0) == 0x80;) --n;       // no half letter at the end
    std::string s((const char*)d, n);
    for (size_t i = 0; i < s.size(); ++i) if ((unsigned char)s[i] < 32) s[i] = ' ';             // one line each
    return s;
}
inline void write() {                                    // over the old bytes in one go: no rename() in /dev/shmem
    static unsigned seq = 0;
    const State& s = now();
    char b[900];
    const int n = snprintf(b, sizeof b, "seq=%u\nstate=%d\nposition=%lld\nduration=%lld\ntitle=%s\nartist=%s\n", ++seq, s.state,
                           s.position, s.duration, s.title.c_str(), s.artist.c_str());
    if (n <= 0 || n >= (int)sizeof b) return;
    int w = n;
    struct stat st;
    if (!stat(file(), &st)) while (w < (int)st.st_size && w < (int)sizeof b) b[w++] = '\n';
    const int fd = open(file(), O_WRONLY | O_CREAT, 0600);
    if (fd < 0) return;
    if (::write(fd, b, (size_t)w) == w) (void)!ftruncate(fd, n);
    close(fd);
}
inline void message(uint16_t id, const uint8_t* b, size_t len) {
    if (!b) return;
    State& s = now();
    unsigned long long v = 0;
    if (id == 0x8001) {
        const int state = navfile::pb_field(b, len, 1, &v, 0, 0) == 0 ? (int)v : 0;
        v = 0;
        const long long at = navfile::pb_field(b, len, 3, &v, 0, 0) == 0 ? (long long)v : 0;
        if (state == s.state && at == s.position) return;
        s.state = state; s.position = at;
    } else if (id == 0x8003) {
        s.title = text(b, len, 1); s.artist = text(b, len, 2);
        v = 0;
        s.duration = navfile::pb_field(b, len, 6, &v, 0, 0) == 0 && v < 1000000 ? (long long)v : -1;
    } else return;
    write();
}
inline void ended() { now() = State(); unlink(file()); }

}  // namespace mediafile
}  // namespace nbt
#endif
