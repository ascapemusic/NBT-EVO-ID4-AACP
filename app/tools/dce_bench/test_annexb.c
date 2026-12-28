// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: prints the number of access units of a file; "self" runs the built-in cases.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "annexb.h"

static int count(const uint8_t* d, size_t len) {
    size_t pos = 0, n, sum = 0;
    int units = 0;
    while (pos < len && (n = annexb_next_au(d, len, pos)) != 0) { pos += n; sum += n; ++units; }
    assert(sum == len);   // no byte lost
    return units;
}

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "self")) {
        FILE* f = fopen(argv[1], "rb");
        uint8_t* d; long n;
        assert(f);
        fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
        d = malloc(n);
        assert(fread(d, 1, n, f) == (size_t)n);
        printf("%d\n", count(d, n));
        free(d);
        fclose(f);
        return 0;
    }
    {
        static const uint8_t one[] = {0,0,0,1,0x67,1, 0,0,0,1,0x68,1, 0,0,1,0x65,0x88,1};
        static const uint8_t slices[] = {0,0,0,1,0x65,0x88,1, 0,0,1,0x65,0x40,1, 0,0,0,1,0x41,0x9a,1};
        static const uint8_t header[] = {0,0,0,1,0x41,0x9a,1, 0,0,0,1,0x67,1, 0,0,0,1,0x68,1, 0,0,0,1,0x65,0x88};
        static const uint8_t cut[] = {0,0,0,1,0x41,0x9a, 0,0,1};
        assert(count(one, sizeof(one)) == 1);
        assert(count(slices, sizeof(slices)) == 2);
        assert(annexb_next_au(slices, sizeof(slices), 0) == 13);   // 4-byte start code goes with the next unit
        assert(count(header, sizeof(header)) == 2);
        assert(count(cut, sizeof(cut)) == 1);
        puts("annexb: ok");
    }
    return 0;
}
