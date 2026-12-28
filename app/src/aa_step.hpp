// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// What Android Auto's connection is doing, for the status line of iDrive 4's menu page (nbt_aad4_app.cpp, stepText): one line
// "<ms> <text>" in the file NBT_STEP_FILE names (aa.sh: /dev/shmem/nbt-aad-step); not set: nothing is written. "" = done, the
// page's own words again. CarPlay's counterpart is cp_step() in carplay/cp_util.c. Both after the original NBT's (steps.h).
#ifndef NBT_AA_STEP_HPP
#define NBT_AA_STEP_HPP
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace nbt {
inline void aaStep(const char* text) {
    const char* path = getenv("NBT_STEP_FILE");
    if (!path || !*path) return;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    char b[80];                       // always this long: /dev/shmem has no rename, so one write over the old bytes
    memset(b, '\n', sizeof b);
    int n = snprintf(b, sizeof b, "%u %s", (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000), text);
    if (n < 0) return;
    if (n > (int)sizeof b - 1) n = sizeof b - 1;
    b[n] = '\n';
    const int fd = open(path, O_WRONLY | O_CREAT, 0644);
    if (fd < 0) return;
    if (write(fd, b, sizeof b) != (ssize_t)sizeof b) printf("[Step] %s: not written\n", path);
    close(fd);
}
}  // namespace nbt
#endif
