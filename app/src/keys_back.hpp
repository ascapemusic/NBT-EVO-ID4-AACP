// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// NAV, or MEDIA twice within 700 ms, on iDrive's own screens brings the phone's picture back, as on the original NBT
// (nbt_knob.cpp, "NAV opens Android Auto", MediaTwice). MEDIA's first press has to come from outside the picture: in it
// MEDIA is the phone's own. The release of a press that brought the picture back is not the phone's either.
#ifndef NBT_KEYS_BACK_HPP
#define NBT_KEYS_BACK_HPP
#include <stdint.h>
#include <string.h>

namespace nbt {
class KeysBack {
public:
    enum { kTwiceMs = 700 };
    enum Do { kPass, kSwallow, kShow };
    KeysBack() : first_(0), waiting_(false), released_(false), nav_(false), media_(false) {}
    // onScreen: the phone has the controller. may: a phone is there, the driver left its picture, and nothing of the car's
    // (reverse gear, parking view, camera) has the screen.
    Do key(const char* what, bool down, uint32_t now, bool onScreen, bool may) {
        const bool nav = what && !strcmp(what, "NAV"), media = what && !strcmp(what, "MEDIA");
        if (!nav && !media) { if (down) waiting_ = false; return kPass; }
        bool& ours = nav ? nav_ : media_;
        if (!down) {
            const bool was = ours;
            ours = false;
            if (media) released_ = true;
            return was ? kSwallow : kPass;
        }
        if (ours) return kSwallow;                       // a repeat
        bool show = false;
        if (nav) { waiting_ = false; show = may && !onScreen; }
        else {
            show = may && !onScreen && waiting_ && released_ && now - first_ <= (uint32_t)kTwiceMs;
            waiting_ = !show && !onScreen;
            first_ = now;
            released_ = false;
        }
        ours = show;
        return show ? kShow : kPass;
    }
private:
    uint32_t first_;
    bool waiting_, released_, nav_, media_;
};
}  // namespace nbt
#endif
