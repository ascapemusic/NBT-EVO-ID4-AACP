// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The steering wheel's roller while the car plays CarPlay's own sound: up = next, down = previous, press = play / pause, as
// on the original NBT (nbt_knob.cpp, onWheel). iDrive's logs of 2026-12-15 show the same messages of block 15/02:
//   C30 roller, 7f at rest, 80 / 81 up, 7e / 7d down, ff not known;   C31 press, 01 down, 00 up, 03 not known;
//   400 phone button, 01 down. After it the roller belongs to iDrive's phone list, until 4 s without a turn.
// The phone button's press is given too (AAK_HEADSETHOOK, once in 500 ms: one press may come once for each of iDrive's
// receivers): during CarPlay's own calls it answers and ends them, which iDrive cannot, as the car's phone link is closed.
#ifndef CAR_WHEEL_SONGS_HPP
#define CAR_WHEEL_SONGS_HPP
#include "aa_keys.hpp"
#include <stdint.h>

namespace nbt {
namespace car {
class WheelSongs {
public:
    enum { kListMs = 4000, kFlickMs = 150, kPhoneMs = 500 };
    WheelSongs() : last_(0x7F), step_(0), stepMs_(0), list_(false), listMs_(0), down_(false), phone_(false), phoneMs_(0) {}
    // The key for the phone, 0: none. The same message may come more than once.
    uint32_t feed(int fkt, uint8_t v, uint32_t now) {
        if (fkt == 0x400) {
            if (v != 1) return 0;
            const bool again = phone_ && now - phoneMs_ < (uint32_t)kPhoneMs;
            list_ = true; listMs_ = now;
            phone_ = true;
            if (!again) phoneMs_ = now;
            return again ? 0 : (uint32_t)AAK_HEADSETHOOK;
        }
        if (fkt != 0xC30 && fkt != 0xC31) return 0;
        if (list_ && now - listMs_ >= (uint32_t)kListMs) list_ = false;
        if (fkt == 0xC31) {
            if (v == 1) { down_ = !list_; return 0; }
            const bool pressed = v == 0 && down_ && !list_;
            down_ = false;
            return pressed ? (uint32_t)AAK_MEDIA_PLAY_PAUSE : 0;
        }
        const uint8_t was = last_;
        last_ = v;
        if (v < 0x70 || v > 0x8E || v == 0x7F || v == was) return 0;
        if (list_) { listMs_ = now; return 0; }
        const int step = v > 0x7F ? 1 : -1;
        const bool flick = step == step_ && now - stepMs_ < (uint32_t)kFlickMs;   // 80 81 80 of one quick turn: one song
        step_ = step;
        stepMs_ = now;
        return flick ? 0 : step > 0 ? (uint32_t)AAK_MEDIA_NEXT : (uint32_t)AAK_MEDIA_PREVIOUS;
    }
private:
    uint8_t last_;
    int step_;
    uint32_t stepMs_;
    bool list_;
    uint32_t listMs_;
    bool down_;
    bool phone_;
    uint32_t phoneMs_;
};
} // namespace car
} // namespace nbt
#endif
