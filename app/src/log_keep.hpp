// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#ifndef NBT_LOG_KEEP_HPP
#define NBT_LOG_KEEP_HPP

// The logs are in memory and gone after a restart of the head unit, just when they would be needed. `nbt-aad --keep-logs
// FOLDER` (aa.sh starts it, a small program of its own) writes what is new in them to the disk every 10 seconds:
//   FOLDER/now   this start of the head unit        FOLDER/1, FOLDER/2   the two before it
// Of each log at most its first 256 KB (NAME) and its last 256 to 512 KB (NAME.a, NAME.b, in turns), of all together 4 MB per
// start; nothing while less than 32 MB are free on the disk. Only files called nbt-*.log: never the hotspot's settings.
// Off: the file logs.off next to aa.sh.

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <map>
#include <string>

namespace nbt {
namespace logkeep {

static const long kPart = 256L * 1024L;
static const long kAll  = 4L * 1024L * 1024L;
static const int  kFiles = 16;                 // logs at most
static const unsigned long long kFree = 32ULL * 1024 * 1024;

inline bool wantedName(const char* n) {
    const size_t l = strlen(n);
    if (l < 9 || l > 60 || strncmp(n, "nbt-", 4) != 0 || strcmp(n + l - 4, ".log") != 0) return false;
    for (; *n; ++n)
        if (!((*n >= 'a' && *n <= 'z') || (*n >= '0' && *n <= '9') || *n == '-' || *n == '.')) return false;
    return true;
}

class Keeper {
public:
    // `mark` is a file in memory: not there means the head unit has started since.
    Keeper(const char* ram, const char* disk, const char* mark, long part = kPart, long all = kAll, unsigned long long freeMin = kFree)
        : ram_(ram), disk_(disk), mark_(mark), now_(disk_ + "/now"), part_(part), all_(all), free_(freeMin), total_(0) {}

    bool begin() {
        if (mkdir(disk_.c_str(), 0700) != 0 && errno != EEXIST) return false;
        struct stat st;
        if (stat(mark_.c_str(), &st) != 0) {
            wipe(disk_ + "/2");
            rename((disk_ + "/1").c_str(), (disk_ + "/2").c_str());
            rename(now_.c_str(), (disk_ + "/1").c_str());
            FILE* f = fopen(mark_.c_str(), "w");
            if (f) fclose(f);
        }
        if (mkdir(now_.c_str(), 0700) != 0 && errno != EEXIST) return false;
        total_ = 0;
        if (DIR* d = opendir(now_.c_str())) {
            while (struct dirent* e = readdir(d)) total_ += sizeOf(now_ + "/" + e->d_name);
            closedir(d);
        }
        return true;
    }

    // Everything new since the last time. False: nothing written because the disk is nearly full.
    bool tick() {
        struct statvfs v;
        if (statvfs(disk_.c_str(), &v) != 0 ||
            (unsigned long long)v.f_bavail * (v.f_frsize ? v.f_frsize : v.f_bsize) < free_) return false;
        DIR* d = opendir(ram_.c_str());
        if (!d) return true;
        while (struct dirent* e = readdir(d))
            if (wantedName(e->d_name) && (logs_.count(e->d_name) || (int)logs_.size() < kFiles)) copy(e->d_name, logs_[e->d_name]);
        closedir(d);
        return true;
    }

private:
    struct Log { long at; char end; Log() : at(0), end(0) {} };

    static long sizeOf(const std::string& p) {
        struct stat st;
        return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode) ? (long)st.st_size : 0;
    }
    static void wipe(const std::string& folder) {      // one of our own folders: files only
        if (DIR* d = opendir(folder.c_str())) {
            while (struct dirent* e = readdir(d))
                if (!strncmp(e->d_name, "nbt-", 4)) unlink((folder + "/" + e->d_name).c_str());
            closedir(d);
        }
        rmdir(folder.c_str());
    }
    void copy(const char* name, Log& l) {
        const std::string from = ram_ + "/" + name;
        const long size = sizeOf(from);
        if (size < l.at) l.at = 0;                     // the program started again: a new log
        if (size == l.at) return;
        const int in = open(from.c_str(), O_RDONLY);
        if (in < 0) return;
        if (size - l.at > 3 * part_) l.at = size - 2 * part_;    // far behind: its end is what counts
        std::string out = now_ + "/" + name;
        int fd = -1;
        char b[4096];
        if (lseek(in, l.at, SEEK_SET) == l.at) {
            while (l.at < size) {
                const long want = size - l.at < (long)sizeof b ? size - l.at : (long)sizeof b;
                const long n = (long)read(in, b, want);
                if (n <= 0) break;
                if (fd < 0 && (fd = place(out, l, n)) < 0) break;
                if (write(fd, b, n) != n) break;
                l.at += n; total_ += n;
                if (sizeOf(target(out, l)) >= part_) { fsync(fd); close(fd); fd = -1; }
            }
        }
        if (fd >= 0) { fsync(fd); close(fd); }
        close(in);
    }
    static std::string target(const std::string& out, const Log& l) { return l.end ? out + "." + l.end : out; }
    // The file that takes the next n bytes: the first part until it is full, then .a and .b in turns.
    int place(const std::string& out, Log& l, long n) {
        const std::string cur = target(out, l);
        const bool full = sizeOf(cur) + n > part_;
        Log other = l;
        other.end = l.end == 'a' ? 'b' : 'a';
        const std::string next = target(out, other);
        if (full && total_ - sizeOf(next) + n <= all_) {
            total_ -= sizeOf(next);
            unlink(next.c_str());
            l.end = other.end;
        } else if (l.end && (full || total_ + n > all_)) {   // no room for another part: this one begins again
            total_ -= sizeOf(cur);
            unlink(cur.c_str());
        } else if (full) return -1;
        if (total_ + n > all_) return -1;
        return open(target(out, l).c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
    }

    std::string ram_, disk_, mark_, now_;
    long part_, all_;
    unsigned long long free_;
    long total_;
    std::map<std::string, Log> logs_;
};

inline volatile sig_atomic_t& stopAsked() { static volatile sig_atomic_t v = 0; return v; }
inline void onStop(int) { stopAsked() = 1; }

inline int run(int argc, char** argv) {
    if (argc < 3) { printf("--keep-logs FOLDER\n"); return 2; }
    signal(SIGTERM, onStop);
    signal(SIGINT, onStop);
    signal(SIGHUP, SIG_IGN);
    Keeper k("/dev/shmem", argv[2], "/dev/shmem/nbt-aad-logs-kept");
    if (!k.begin()) { printf("[Logs] no folder %s: %s\n", argv[2], strerror(errno)); return 1; }
    bool full = false;
    for (unsigned n = 0; ; ++n) {
        const bool last = stopAsked() != 0;
        if (last || n % 20 == 0) {
            const bool ok = k.tick();
            if (!ok != full) { full = !ok; printf("[Logs] %s\n", full ? "the disk is nearly full: not kept" : "kept again"); fflush(stdout); }
        }
        if (last) return 0;
        usleep(500000);
    }
}

} // namespace logkeep
} // namespace nbt

#endif
