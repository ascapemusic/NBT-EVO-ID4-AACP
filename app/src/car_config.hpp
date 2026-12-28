// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CONFIG_HPP
#define CAR_CONFIG_HPP

// The car's screen, the phone's picture on it, and the make of the car.

#include <stdlib.h>
#include <string.h>

namespace nbt {

enum { kPanelWidth = 1280, kPanelHeight = 480 };

// What the phone draws. The panel shows its top 480 rows 1:1; the phone is told to keep its controls there (sdr_builder).
enum { kCanvasWidth = 1280, kCanvasHeight = 720 };

enum CarMake { MAKE_BMW, MAKE_MINI, MAKE_ROLLS_ROYCE };

inline const char* carMakeName(CarMake m) {
    return m == MAKE_MINI ? "MINI" : m == MAKE_ROLLS_ROYCE ? "Rolls-Royce" : "BMW";
}

// NBT_VEHICLE = bmw, mini or rollsroyce ("Car brand" in Settings); anything else is a BMW.
inline CarMake carMake() {
    const char* v = getenv("NBT_VEHICLE");
    if (v && strcmp(v, "mini") == 0) return MAKE_MINI;
    if (v && strcmp(v, "rollsroyce") == 0) return MAKE_ROLLS_ROYCE;
    return MAKE_BMW;
}

} // namespace nbt

#endif // CAR_CONFIG_HPP
