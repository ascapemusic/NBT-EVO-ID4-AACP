// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for src/spp_rereg.hpp: the re-registration schedule and the hold after a request of the phone.
#include "spp_rereg.hpp"
#include <assert.h>
#include <stdio.h>
using namespace nbt;

int main() {
    // Schedule: base interval for the first 2 minutes, then every 30 s; 0 = off; a long base stays as is.
    assert(sppReregIntervalSec(0, 5) == 5);
    assert(sppReregIntervalSec(23, 5) == 5);
    assert(sppReregIntervalSec(24, 5) == kSppReregSlowSec);
    assert(sppReregIntervalSec(3, 0) == 0);
    assert(sppReregIntervalSec(0, 60) == 60 && sppReregIntervalSec(9, 60) == 60);
    // NBT_SPP_REREG_HOLD_S: unset = 30, 0 / negative = no hold, clamped at 600.
    assert(sppReregHoldSetting(NULL) == kSppReregHoldSec && sppReregHoldSetting("") == kSppReregHoldSec);
    assert(sppReregHoldSetting("0") == 0 && sppReregHoldSetting("-4") == 0);
    assert(sppReregHoldSetting("45") == 45 && sppReregHoldSetting("99999") == 600);
    printf("test_spp_rereg OK\n");
    return 0;
}
