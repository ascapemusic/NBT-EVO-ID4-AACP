// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for ram_log.hpp: the size limits of the logs in memory, and the head unit's software version.
#include "ram_log.hpp"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

using namespace nbt;

static std::string slurp(const std::string& path) {
    std::string s;
    FILE* f = fopen(path.c_str(), "r");
    assert(f);
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) s.append(b, n);
    fclose(f);
    return s;
}

int main() {
    char dir[] = "/tmp/nbt-ramlog-XXXXXX";
    assert(mkdtemp(dir));
    const std::string log = std::string(dir) + "/log", version = std::string(dir) + "/version";

    // nbt-aad stops logging before the file has 5 MB.
    assert(ramlog::kMaxBytes == 5L * 1024 * 1024);
    assert(!ramlog::daemonMustStop(1024 * 1024) && !ramlog::daemonMustStop(ramlog::kMaxBytes - ramlog::kHeadroom - 1));
    assert(ramlog::daemonMustStop(ramlog::kMaxBytes - ramlog::kHeadroom) && ramlog::daemonMustStop(ramlog::kMaxBytes));

    // The small programs start their file again.
    fflush(stdout);
    const int out = dup(STDOUT_FILENO);
    assert(freopen(log.c_str(), "w", stdout));
    for (int i = 0; i < 99; ++i) printf("0123456789");
    const bool early = ramlog::startAgain(1000);
    printf("0123456789");
    const bool full = ramlog::startAgain(1000);
    printf("next\n");
    fflush(stdout);
    dup2(out, STDOUT_FILENO);
    close(out);
    assert(!early && full);
    assert(slurp(log) == "[Log] 1000 bytes were full: started again\nnext\n");

    // The version file has CRLF line ends in the car.
    FILE* f = fopen(version.c_str(), "w");
    assert(f);
    fputs("NBTevo_D15252I\r\nmore\r\n", f);
    fclose(f);
    char v[64];
    huVersion(v, sizeof(v), version.c_str());
    assert(std::string(v) == "NBTevo_D15252I");
    huVersion(v, sizeof(v), (version + "-none").c_str());
    assert(std::string(v) == "unknown");

    unlink(log.c_str());
    unlink(version.c_str());
    rmdir(dir);
    printf("test_ram_log OK\n");
    return 0;
}
