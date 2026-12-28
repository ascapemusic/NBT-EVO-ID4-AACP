// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Splits an H.264 Annex B stream into access units (one per picture). Plain C, host-tested (test_annexb.c).
#ifndef DCE_BENCH_ANNEXB_H
#define DCE_BENCH_ANNEXB_H
#include <stddef.h>
#include <stdint.h>

// Offset of the next 00 00 01 at or after pos, or len when there is none.
static size_t annexb_start(const uint8_t* d, size_t len, size_t pos) {
    for (; pos + 3 <= len; ++pos)
        if (d[pos] == 0 && d[pos + 1] == 0 && d[pos + 2] == 1) return pos;
    return len;
}

// Length of the access unit that begins at pos (0 at the end of the stream). A new one starts after a slice with a
// slice whose first_mb_in_slice is 0, or with SEI, SPS, PPS, AUD or types 14..18.
static size_t annexb_next_au(const uint8_t* d, size_t len, size_t pos) {
    size_t s = annexb_start(d, len, pos);
    int slice = 0;
    while (s < len) {
        const int type = s + 3 < len ? d[s + 3] & 31 : 0;
        const int vcl = type == 1 || type == 5;
        const int first = vcl && s + 4 < len && (d[s + 4] & 0x80);   // ue(v) 0 is a single 1 bit
        if (slice && (first || (type >= 6 && type <= 9) || (type >= 14 && type <= 18))) {
            if (s > pos && d[s - 1] == 0) --s;   // the 4-byte start code belongs to the new unit
            return s - pos;
        }
        if (vcl) slice = 1;
        s = annexb_start(d, len, s + 3);
    }
    return len - pos;
}
#endif
