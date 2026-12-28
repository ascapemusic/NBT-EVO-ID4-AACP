// SPDX-License-Identifier: GPL-3.0-only
// Host test of src/aa_back_home.hpp: BACK on an Android phone with and without a change of the picture.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include "aa_back_home.hpp"
static std::vector<uint8_t> nal(int type, size_t n) {
    std::vector<uint8_t> v(n, 0x55); v[0] = v[1] = v[2] = 0; v[3] = 1; v[4] = (uint8_t)(0x60 | type); return v;
}
int main() {
    nbt::AaBackHome h;
    unsigned ch = 0;
    std::vector<uint8_t> big = nal(1, 5000), idle = nal(1, 500), key = nal(5, 60000), sps = nal(7, 60000);
    h.back(1000); assert(!h.poll(1500, &ch));
    h.frame(&idle[0], idle.size()); h.frame(&key[0], key.size()); h.frame(&sps[0], sps.size());
    assert(h.poll(1800, &ch) == 2 && ch == 0 && !h.poll(9000, &ch));          // a still screen, asked for once
    h.back(1000); h.frame(&big[0], big.size()); assert(h.poll(1800, &ch) == 1 && ch == 4400);
    h.back(1000); h.other(); assert(!h.poll(5000, &ch));                      // another key in between
    setenv("NBT_BACK_HOME", "0", 1); h.back(1000); assert(!h.poll(5000, &ch));
    printf("[PASS] test_aa_back_home\n");
    return 0;
}
