// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// What nbt-aad.log may contain by default (#324). Users post their logs publicly, so by default the log leaves out:
//   - the phone's Bluetooth address (all but the last two bytes),
//   - raw DSI payload bytes (they carry the phone's name and address, contact data, ...).
// NBT_VERBOSE=1 logs all of it again, together with every Android Auto frame (aa_session.cpp).
#ifndef NBT_LOG_PRIVACY_HPP
#define NBT_LOG_PRIVACY_HPP

#include "nbt_env.hpp"

#include <stdio.h>
#include <string>

namespace nbt {

inline bool logVerbose() {
    static int v = -1;
    if (v < 0) v = envFlag("NBT_VERBOSE") > 0 ? 1 : 0;
    return v == 1;
}

} // namespace nbt

#endif
