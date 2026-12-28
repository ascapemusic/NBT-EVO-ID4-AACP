// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_VIDEO_DCE_RULES_HPP
#define NBT_VIDEO_DCE_RULES_HPP

// Decisions of the iDrive 4 video path (video/dce_player.hpp), kept free of hardware so they run in
// tests/test_dce_rules.cpp.

#include "lm_geometry.hpp"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace nbt {

// The H.264 decoder writes a border around each picture: the picture starts at (kDcePadX, kDcePadY) in its buffer.
enum { kDcePadX = 32, kDcePadY = 24 };
inline int dceAlign16(int v) { return (v + 15) & ~15; }
inline int dceBufferWidth(int w) { return (dceAlign16(w) + 2 * kDcePadX + 127) & ~127; }
inline int dceBufferHeight(int h) { return dceAlign16(h) + 4 * kDcePadY; }

// True when the access unit needs the stored SPS/PPS in front of it: a keyframe that does not bring its own.
inline bool dceNeedsConfig(const uint8_t* d, size_t n) {
    for (size_t i = 0; i + 3 < n; ++i) {
        if (d[i] || d[i + 1] || d[i + 2] != 1) continue;
        const int type = d[i + 3] & 31;
        if (type == 7) return false;
        if (type == 5) return true;
        if (type >= 1 && type <= 4) return false;
        i += 2;
    }
    return false;
}

// The render order of iDrive's layer with `surface` on top (shown) or without it, keeping every surface somebody else
// put there. `dump` is the output of `LayerManagerControl get layer`. False when it holds no readable order: then the
// factory's, iDrive's surface 256 alone, is what remains.
// `overlay` (the volume pill's surface, 0 = none) goes first, above the picture, while shown and is taken out with it.
inline bool dceRenderOrder(const char* dump, int surface, bool shown, char* out, size_t size, int overlay = 0) {
    int ids[8];
    int n = lmParseRenderOrder(dump, ids, 8);
    const bool ok = n > 0;
    if (!ok) { ids[0] = 256; n = 1; }
    size_t used = 0;
    out[0] = 0;
    if (shown && overlay > 0) used = (size_t)snprintf(out, size, "0x%x,", (unsigned)overlay);
    if (shown) used += (size_t)snprintf(out + used, size - used, "0x%x", (unsigned)surface);
    for (int i = 0; i < n && used + 12 < size; ++i)
        if (ids[i] != surface && (overlay <= 0 || ids[i] != overlay))
            used += (size_t)snprintf(out + used, size - used, "%s0x%x", used ? "," : "", (unsigned)ids[i]);
    if (!used) snprintf(out, size, "0x100");
    return ok;
}

// iDrive rewrote its layer's render order behind our back (seen 2026-12-15: a phone call left iDrive's main menu
// on screen, Android Auto gone): true when the order reads fine and `surface` is no longer in it.
inline bool dceOrderLost(const char* dump, int surface) {
    int ids[8];
    const int n = lmParseRenderOrder(dump, ids, 8);
    if (n <= 0) return false;                     // unreadable: no verdict
    for (int i = 0; i < n; ++i)
        if (ids[i] == surface) return false;
    return true;
}

// Android Auto covers the reversing camera on iDrive 4, so it steps aside while the car reports reverse. A gear not
// reported yet (the car sends it only when the selector moves, seen 2026-12-15) does not hold it back: going into
// reverse is itself a report. `live`: the source of the gear is still connected; without it reverse would go unseen.
// gearAction false (NBT_GEAR_ACTION=0) is for tests in a parked car.
inline bool dceGearAllows(bool gearAction, int gear, int reverse, bool live) {
    return !gearAction || (live && gear != reverse);
}

// iDrive 4 has no Android Auto entry in its menu: a key pressed twice within `windowMs` brings Android Auto back.
// press() with the time of each press; true on the second of two quick ones (a third starts over).
struct DoublePress {
    uint32_t last;
    DoublePress() : last(0) {}
    bool press(uint32_t nowMs, uint32_t windowMs) {
        const bool twice = last != 0 && nowMs - last <= windowMs;
        last = twice ? 0 : (nowMs | 1u);
        return twice;
    }
};

} // namespace nbt
#endif
