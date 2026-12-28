// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// iDrive 4: the volume bar over Android Auto or CarPlay, drawn like iDrive's own (same box, track and gold fill, measured from
// the car, aa_volume_bar_art.hpp) with the icon and name of whichever is on the screen. Drawn from the level the
// car reports, so it follows the knob at once; nothing of iDrive's screen is read (the copy of iDrive's own bar lagged
// and, when it closed, showed iDrive's menu for a moment: car 2026-12-15).
// Pure drawing into a 0xAARRGGBB canvas; unit test tests/test_aa_volume_bar.cpp.
#ifndef NBT_AA_VOLUME_BAR_HPP
#define NBT_AA_VOLUME_BAR_HPP

#include "aa_volume_bar_art.hpp"
#include "volume_pill.hpp"

namespace nbt {

inline uint32_t aaBarLerp(uint32_t a, uint32_t b, int num, int den) {
    if (den <= 0) return a;
    uint32_t r = 0;
    for (int s = 0; s < 24; s += 8) {
        const int ca = (int)((a >> s) & 0xFF), cb = (int)((b >> s) & 0xFF);
        r |= (uint32_t)(ca + (cb - ca) * num / den) << s;
    }
    return r;
}

inline uint32_t aaBarOver(uint32_t top, int alpha, uint32_t under) {   // top's colour at alpha 0..255 over under
    return 0xFF000000u | aaBarLerp(under & 0xFFFFFF, top & 0xFFFFFF, alpha, 255);
}

// The whole canvas: transparent, with the bar at iDrive's place (1280x480 panel coordinates; a canvas smaller than the
// box gets what fits). pct 0..100; carplay = "Apple CarPlay" instead of "Android Auto".
inline void aaBarPaint(PillCanvas& cv, int pct, bool carplay = false) {
    const uint32_t* const iconArt = carplay ? kAaBarIconCp : kAaBarIcon;
    const uint8_t* const labelArt = carplay ? kAaBarLabelCp : kAaBarLabel;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    for (int y = 0; y < cv.h; ++y)
        for (int x = 0; x < cv.w; ++x) cv.px[y * cv.stride + x] = 0;
    #define NBT_AABAR_PUT(X, Y, C) do { if ((X) >= 0 && (X) < cv.w && (Y) >= 0 && (Y) < cv.h) cv.px[(Y) * cv.stride + (X)] = (C); } while (0)
    #define NBT_AABAR_GET(X, Y) (((X) >= 0 && (X) < cv.w && (Y) >= 0 && (Y) < cv.h) ? cv.px[(Y) * cv.stride + (X)] : 0u)
    // box
    for (int y = kAaBarY0; y <= kAaBarY1; ++y) {
        const uint32_t* r = kAaBarRows[y - kAaBarY0];
        for (int x = kAaBarX0; x <= kAaBarX1; ++x) {
            uint32_t c;
            if (x == kAaBarX0) c = r[0];
            else if (x == kAaBarX0 + 1) c = r[1];
            else if (x == kAaBarX1) c = r[4];
            else if (x <= kAaBarSampleL) c = r[2];
            else if (x >= kAaBarSampleR) c = r[3];
            else c = aaBarLerp(r[2], r[3], x - kAaBarSampleL, kAaBarSampleR - kAaBarSampleL);
            NBT_AABAR_PUT(x, y, 0xFF000000u | c);
        }
    }
    // track: frame lines, black inside, right edge
    const int fx0 = kAaBarTrackX0 - 2, fx1 = kAaBarTrackX1 + 1;   // 445 .. 889
    for (int x = fx0; x <= fx1; ++x) {
        NBT_AABAR_PUT(x, kAaBarTrackY0 - 2, 0xFF000000u | kAaBarTrackTop);
        NBT_AABAR_PUT(x, kAaBarTrackY0 - 1, 0xFF000000u | kAaBarTrackTop2);
        for (int y = kAaBarTrackY0; y <= kAaBarTrackY1; ++y) NBT_AABAR_PUT(x, y, 0xFF000000u);
        NBT_AABAR_PUT(x, kAaBarTrackY1 + 1, 0xFF000000u | kAaBarTrackBot0);
        NBT_AABAR_PUT(x, kAaBarTrackY1 + 2, 0xFF000000u | kAaBarTrackBot1);
        NBT_AABAR_PUT(x, kAaBarTrackY1 + 3, 0xFF000000u | kAaBarTrackBot);
    }
    for (int i = 0; i < 20; ++i) NBT_AABAR_PUT(fx1, kAaBarTrackY0 - 2 + i, 0xFF000000u | kAaBarTrackRight[i]);
    // fill: dim gold at the start to bright gold at the tip, then iDrive's white tip and its fade
    const int span = kAaBarTrackX1 - kAaBarTrackX0 + 1;
    const int fillW = (span * pct + 50) / 100;
    if (fillW > 0) {
        const int end = kAaBarTrackX0 + fillW - 1;   // last column of the fill
        const int tipStart = end - 5;                // 6 bright columns end the fill, 6 fading ones follow it
        for (int y = kAaBarTrackY0; y <= kAaBarTrackY1; ++y) {
            const int row = y - kAaBarTrackY0;
            for (int x = kAaBarTrackX0; x < tipStart; ++x)
                NBT_AABAR_PUT(x, y, 0xFF000000u | aaBarLerp(kAaBarFillDim[row], kAaBarFillBright[row], x - kAaBarTrackX0,
                                                              tipStart - kAaBarTrackX0));
            for (int k = 0; k < kAaBarTipCols; ++k) {
                const int x = tipStart + k;
                if (x < kAaBarTrackX0 || x > kAaBarTrackX1) continue;
                NBT_AABAR_PUT(x, y, 0xFF000000u | kAaBarTip[row][k]);
            }
        }
    }
    // icon and label
    for (int y = 0; y < kAaBarIconH; ++y)
        for (int x = 0; x < kAaBarIconW; ++x) {
            const uint32_t p = iconArt[y * kAaBarIconW + x];
            const int a = (int)(p >> 24);
            if (!a) continue;
            const int X = kAaBarIconX + x, Y = kAaBarIconY + y;
            NBT_AABAR_PUT(X, Y, aaBarOver(p, a, NBT_AABAR_GET(X, Y)));
        }
    for (int y = 0; y < kAaBarLabelH; ++y)
        for (int x = 0; x < kAaBarLabelW; ++x) {
            const int a = labelArt[y * kAaBarLabelW + x];
            if (!a) continue;
            const int X = kAaBarLabelX + x, Y = kAaBarLabelY + y;
            if (X > kAaBarX1 - 2) continue;
            NBT_AABAR_PUT(X, Y, aaBarOver(0xEDEDED, a, NBT_AABAR_GET(X, Y)));
        }
    #undef NBT_AABAR_PUT
    #undef NBT_AABAR_GET
}

} // namespace nbt

#endif // NBT_AA_VOLUME_BAR_HPP
