// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// aa_volume_bar.hpp: the volume bar in iDrive's style. Checks the box, the fill length per level, the label and icon,
// and that everything outside the box stays transparent. With an argument it also writes the 0/15/50/100 % bars as
// one PPM for a look by eye.
#include "aa_volume_bar.hpp"

#include <assert.h>
#include <stdio.h>
#include <vector>

using namespace nbt;

static int fillEnd(const std::vector<uint32_t>& px, int y) {   // last column of the track that is not black
    int last = -1;
    for (int x = kAaBarTrackX0; x <= kAaBarTrackX1; ++x)
        if ((px[y * 1280 + x] & 0xFFFFFF) != 0) last = x;
    return last;
}

int main(int argc, char** argv) {
    std::vector<uint32_t> px(1280 * 480);
    BarCanvas cv;
    cv.px = &px[0];
    cv.w = 1280;
    cv.h = 480;
    cv.stride = 1280;
    const int mid = (kAaBarTrackY0 + kAaBarTrackY1) / 2;
    FILE* f = argc > 1 ? fopen(argv[1], "wb") : NULL;
    if (f) fprintf(f, "P6\n%d %d\n255\n", kAaBarX1 - kAaBarX0 + 1, 4 * (kAaBarY1 - kAaBarY0 + 1));
    const int levels[4] = {0, 15, 50, 100};
    for (int i = 0; i < 4; ++i) {
        aaBarPaint(cv, levels[i]);
        // outside the box: transparent; the box: opaque
        assert(px[0] == 0 && px[(kAaBarY0 - 1) * 1280 + 600] == 0 && px[(kAaBarY1 + 1) * 1280 + 600] == 0);
        assert(px[kAaBarY0 * 1280 + kAaBarX0 - 1] == 0 && px[kAaBarY0 * 1280 + kAaBarX1 + 1] == 0);
        assert((px[300 * 1280 + 600] >> 24) == 0xFF && (px[kAaBarY1 * 1280 + kAaBarX1] >> 24) == 0xFF);
        // the fill (with its fading tip) grows with the level
        const int end = fillEnd(px, mid);
        const int span = kAaBarTrackX1 - kAaBarTrackX0 + 1;
        if (levels[i] == 0) assert(end == -1);
        else assert(end >= kAaBarTrackX0 + span * levels[i] / 100 - 2 && end <= kAaBarTrackX0 + span * levels[i] / 100 + 7);
        // label and icon are there: bright pixels in the label's area, coloured ones in the icon's
        int bright = 0, icon = 0;
        for (int y = kAaBarLabelY; y < kAaBarLabelY + kAaBarLabelH; ++y)
            for (int x = kAaBarLabelX; x < kAaBarLabelX + kAaBarLabelW && x < kAaBarX1; ++x)
                if ((px[y * 1280 + x] & 0xFF) > 200) ++bright;
        for (int y = kAaBarIconY; y < kAaBarIconY + kAaBarIconH; ++y)
            for (int x = kAaBarIconX; x < kAaBarIconX + kAaBarIconW; ++x) {
                const uint32_t p = px[y * 1280 + x];
                if (((p >> 16) & 0xFF) + 40 < (p & 0xFF)) ++icon;   // bluer than red: the logo's blue
            }
        assert(bright > 200 && icon > 50);
        if (f)
            for (int y = kAaBarY0; y <= kAaBarY1; ++y)
                for (int x = kAaBarX0; x <= kAaBarX1; ++x) {
                    const uint32_t p = px[y * 1280 + x];
                    const unsigned char rgb[3] = {(unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p};
                    fwrite(rgb, 1, 3, f);
                }
    }
    // out of range levels are clamped
    aaBarPaint(cv, 150);
    assert(fillEnd(px, mid) == kAaBarTrackX1);
    aaBarPaint(cv, -5);
    assert(fillEnd(px, mid) == -1);
    // CarPlay: the same bar with its own icon (green) and label; the box and track are the same
    aaBarPaint(cv, 50);
    const std::vector<uint32_t> aa = px;
    aaBarPaint(cv, 50, true);
    int green = 0, bright = 0, differ = 0, outside = 0;
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 1280; ++x) {
            const uint32_t p = px[y * 1280 + x];
            const bool inIcon = x >= kAaBarIconX && x < kAaBarIconX + kAaBarIconW && y >= kAaBarIconY && y < kAaBarIconY + kAaBarIconH;
            const bool inLabel = x >= kAaBarLabelX && x < kAaBarLabelX + kAaBarLabelW && y >= kAaBarLabelY && y < kAaBarLabelY + kAaBarLabelH;
            if (inIcon && ((p >> 8) & 0xFF) > ((p >> 16) & 0xFF) + 60) ++green;
            if (inLabel && (p & 0xFF) > 200) ++bright;
            if (p != aa[y * 1280 + x]) ++(inIcon || inLabel ? differ : outside);
        }
    assert(green > 200 && bright > 200 && differ > 500 && outside == 0);
    if (argc > 2 && (f ? fclose(f) : 0, f = fopen(argv[2], "wb"))) {
        fprintf(f, "P6\n%d %d\n255\n", kAaBarX1 - kAaBarX0 + 1, kAaBarY1 - kAaBarY0 + 1);
        for (int y = kAaBarY0; y <= kAaBarY1; ++y)
            for (int x = kAaBarX0; x <= kAaBarX1; ++x) {
                const uint32_t p = px[y * 1280 + x];
                const unsigned char rgb[3] = {(unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p};
                fwrite(rgb, 1, 3, f);
            }
    }
    if (f) fclose(f);
    printf("test_aa_volume_bar OK\n");
    return 0;
}
