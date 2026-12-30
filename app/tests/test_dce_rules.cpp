// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for video/dce_rules.hpp: buffer sizes, the stored SPS/PPS, iDrive's layer order and the gear rule.
#include "video/dce_rules.hpp"

#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace nbt;

static bool order(const char* dump, bool shown, const char* want) {
    char out[96];
    const bool ok = dceRenderOrder(dump, 1282, shown, out, sizeof(out));
    if (strcmp(out, want)) printf("got %s, want %s\n", out, want);
    assert(!strcmp(out, want));
    return ok;
}

int main() {
    // The sizes the decoder ran with on the car.
    assert(dceBufferWidth(1280) == 1408 && dceBufferHeight(720) == 816);
    assert(dceBufferHeight(1080) == 1088 + 96);

    const uint8_t idr[] = { 0, 0, 0, 1, 0x65, 0x88, 0x80 }, p[] = { 0, 0, 0, 1, 0x41, 0x9a }, sps[] = { 0, 0, 1, 0x67, 0x42,
        0, 0, 1, 0x68, 0xce, 0, 0, 1, 0x65, 0x88 }, aud[] = { 0, 0, 1, 9, 0x10, 0, 0, 1, 0x65, 0x88 };
    assert(dceNeedsConfig(idr, sizeof(idr)) && dceNeedsConfig(aud, sizeof(aud)));
    assert(!dceNeedsConfig(p, sizeof(p)) && !dceNeedsConfig(sps, sizeof(sps)));
    assert(!dceNeedsConfig(idr, 4) && !dceNeedsConfig(NULL, 0));

    const char* const factory = "    - surface render order: 256(0x100),\n";
    assert(order(factory, true, "0x502,0x100") && order(factory, false, "0x100"));
    const char* const shown = "    - surface render order: 1282(0x502), 256(0x100),\n";
    assert(order(shown, true, "0x502,0x100") && order(shown, false, "0x100"));
    // A surface somebody else put there stays.
    const char* const other = "  - surface render order: 1282(0x502), 40(0x28), 256(0x100),\n";
    assert(order(other, true, "0x502,0x28,0x100") && order(other, false, "0x28,0x100"));
    assert(!order("layer not found\n", false, "0x100") && !order("", true, "0x502,0x100"));
    assert(order("surface render order: 1282(0x502),\n", false, "0x100"));   // only ours left: the factory order
    // iDrive rewrote its layer: our surface gone from a readable order
    assert(dceOrderLost("  - surface render order: 256(0x100),\n", 1282));
    assert(!dceOrderLost("  - surface render order: 1281(0x501), 1282(0x502), 256(0x100),\n", 1282));
    assert(!dceOrderLost("layer not found\n", 1282) && !dceOrderLost("", 1282));
    {   // the volume pill (surface 1281) above the picture while shown, out with it when hidden
        char out[96];
        const char* const pill = "  - surface render order: 1281(0x501), 1282(0x502), 256(0x100),\n";
        dceRenderOrder(factory, 1282, true, out, sizeof(out), 1281);
        assert(!strcmp(out, "0x501,0x502,0x100"));
        dceRenderOrder(pill, 1282, true, out, sizeof(out), 1281);
        assert(!strcmp(out, "0x501,0x502,0x100"));
        dceRenderOrder(pill, 1282, false, out, sizeof(out), 1281);
        assert(!strcmp(out, "0x100"));
    }

    assert(dceGearAllows(true, 3, 2, true) && dceGearAllows(true, 4, 2, true));
    assert(!dceGearAllows(true, 2, 2, true));       // reverse
    assert(dceGearAllows(true, -1, 2, true));       // nobody has said it: shown (reverse is a report of its own)
    assert(!dceGearAllows(true, 4, 2, false));      // the source went away: reverse would not be noticed
    assert(dceGearAllows(false, -1, 2, false) && dceGearAllows(false, 2, 2, true));
    {
        DoublePress d;
        assert(!d.press(1000, 800) && d.press(1500, 800));     // twice quickly
        assert(!d.press(1600, 800));                           // a third starts over
        assert(!d.press(3000, 800) && !d.press(3900, 800));    // too slow: each one is a first press
        assert(d.press(4400, 800));
    }
    printf("test_dce_rules OK\n");
    return 0;
}
