/* Host test helper (tests/test_carplay_sound_host.py): 16-bit mono sound to Opus packets of 20 ms and back, each packet
 * behind its length (16 bits, high byte first).   opus_tool enc|dec RATE < in > out
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cp.h"

int main(int argc, char** argv)
{
    const int rate = argc > 2 ? atoi(argv[2]) : 0;
    unsigned char b[2000];
    short pcm[5760 * 2];
    int n;
    if (rate && !strcmp(argv[1], "enc")) {
        struct encoder* e = encoder_open(rate, 1);
        while (e && fread(pcm, 2, (size_t)rate / 50, stdin) == (size_t)rate / 50) {
            n = encoder_run(e, pcm, (unsigned)rate / 50, b + 2, sizeof(b) - 2);
            b[0] = (unsigned char)(n >> 8);
            b[1] = (unsigned char)n;
            fwrite(b, 1, (size_t)n + 2, stdout);
        }
        return !e;
    }
    if (rate && !strcmp(argv[1], "dec")) {
        struct decoder* d = decoder_open(CODEC_OPUS, rate, 1);
        while (d && fread(b, 1, 2, stdin) == 2) {
            const size_t k = (size_t)(b[0] << 8 | b[1]);
            if (k > sizeof(b) || fread(b, 1, k, stdin) != k || (n = decoder_run(d, b, (unsigned)k, pcm, 5760)) < 0)
                return 1;
            fwrite(pcm, 2 * (size_t)decoder_channels(d), (size_t)n, stdout);
        }
        return !d;
    }
    return 2;
}
