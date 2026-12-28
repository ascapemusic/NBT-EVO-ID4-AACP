// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_RAM_LOG_HPP
#define NBT_RAM_LOG_HPP

// The logs in memory (/dev/shmem, gone after a restart of the head unit), and the head unit's software version for them.

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace nbt {
namespace ramlog {

static const char* const kDaemonPath = "/dev/shmem/nbt-aad.log";   // fresh per run
static const long        kMaxBytes   = 5L * 1024L * 1024L;         // never exceeded
// nbt-aad logs with printf, so it checks the file's size from its 250 ms main loop instead of per line: it stops
// once the file is within kHeadroom of the cap (far more than it can print in 250 ms).
static const long        kHeadroom   = 256L * 1024L;
static const char* const kFullLine   = "[Log] RAM log full (5 MB cap): no more lines are logged to RAM until the next start\n";

inline bool daemonMustStop(long size, long maxBytes = kMaxBytes) { return size >= maxBytes - kHeadroom; }

// For the small programs that aa.sh starts with their output in a RAM file (--id4-bt, --id4-cluster): at maxBytes the file
// starts again, so that days without a restart cannot fill the memory. Called from their loops.
inline bool startAgain(long maxBytes = 2L * 1024L * 1024L) {
    struct stat st;
    fflush(stdout);
    if (fstat(STDOUT_FILENO, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < maxBytes || ftruncate(STDOUT_FILENO, 0) != 0) return false;
    lseek(STDOUT_FILENO, 0, SEEK_SET);
    printf("[Log] %ld bytes were full: started again\n", (long)st.st_size);
    return true;
}

} // namespace ramlog

// ---- head-unit software version (the value iDrive shows under Navigation > Settings > Position and software
// version > Software version, e.g. NBTevo_T21424I). Same file the factory navigation (apnnavc) and Connectivity
// (CarPlay FirmwareRev) read. First line, trimmed; "unknown" if missing.
inline void huVersion(char* out, size_t n, const char* path = NULL) {
    static const char* const kPaths[] = { "/opt/sys/etc/nbt_version.txt", "/etc/nbt_version.txt" };
    if (!out || n == 0) return;
    snprintf(out, n, "unknown");
    for (int i = 0; i < 2; ++i) {
        const char* p = path ? path : kPaths[i];
        FILE* f = fopen(p, "r");
        if (f) {
            char line[96];
            if (fgets(line, sizeof(line), f)) {
                size_t l = strlen(line);
                while (l && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == ' ')) line[--l] = 0;
                if (l) { snprintf(out, n, "%s", line); fclose(f); return; }
            }
            fclose(f);
        }
        if (path) return;
    }
}

} // namespace nbt

#endif
