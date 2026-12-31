// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// NAV, or MEDIA twice within 700 ms, on iDrive's own screens brings the phone's picture back, as on the original NBT
// (nbt_knob.cpp, "NAV opens Android Auto", MediaTwice). MEDIA's first press has to come from outside the picture: in it
// MEDIA is the phone's own. The release of a press that brought the picture back is not the phone's either.
// MENU (1.7, as the NBT's 2.3): once = the phone's own start screen, from its picture and from iDrive's screens alike; twice
// within 700 ms = iDrive's main menu. Only while the menu app keeps the keys from iDrive (idrive_key_hold.hpp): it works out
// with the same MenuTwice which press iDrive gets. With "MENU double press" Off (1.8) every press is iDrive's, in both.
#ifndef NBT_KEYS_BACK_HPP
#define NBT_KEYS_BACK_HPP
#include <stdint.h>
#include <string.h>

namespace nbt {
// A press with the phone's picture on the screen: true = iDrive opens what the key says, and the picture goes. keysPhone: MEDIA,
// TEL and NAV are the phone's (the menu app keeps them from iDrive). OPTIONS: neither phone has anything for it. COM is the RADIO
// button on iDrive 4's controllers (issue 7: a MINI sends MAP for TEL and COM for RADIO), and iDrive has the radio.
inline bool keyOpensIdrive(const char* what, bool keysPhone) {
    if (!what) return false;
    if (!strcmp(what, "OPTIONS") || !strcmp(what, "COM")) return true;
    return !keysPhone && (!strcmp(what, "MEDIA") || !strcmp(what, "NAV") || !strcmp(what, "MAP"));
}

class MenuTwice {
public:
    enum { kTwiceMs = 700, kHoldTwiceMs = 800 };   // the second one for the key hold: rather one press too many for iDrive than a lost one
    MenuTwice() : at_(0), waiting_(false), pair_(false), down_(false) {}
    // A press; phone: MENU is the phone's now. true: this press is. false: iDrive's, as is a repeat of one that was.
    bool press(uint32_t now, uint32_t window, bool phone) {
        if (down_) return false;
        down_ = true;
        if (!phone) { waiting_ = pair_ = false; return false; }
        if ((waiting_ || pair_) && now - at_ <= window) {   // the second one; and what follows it as quickly
            if (waiting_) { waiting_ = false; pair_ = true; at_ = now; }
            return false;
        }
        waiting_ = true;
        pair_ = false;
        at_ = now;
        return true;
    }
    void release() { down_ = false; }
    void other() { waiting_ = pair_ = false; }              // another key was pressed
    bool pair() const { return pair_; }                     // the last press belonged to "twice"
private:
    uint32_t at_;
    bool waiting_, pair_, down_;
};

// MENU's start screen for a phone whose picture is only coming back: once that has been there for 300 ms (before, the phone
// may not have the screen yet and would not act on it), and not after 6 s.
class HomeLater {
public:
    HomeLater() : asked_(0), seen_(0) {}
    void ask(uint32_t now) { seen_ = 0; asked_ = now | 1u; }
    void drop() { asked_ = 0; }
    bool due(uint32_t now, bool onScreen) {                 // the main loop's; true once
        if (!asked_) return false;
        if (now - asked_ > 6000u && (int32_t)(now - asked_) > 0) { asked_ = 0; return false; }
        if (!onScreen) { seen_ = 0; return false; }
        if (!seen_) seen_ = now | 1u;
        if ((int32_t)(now - seen_) < 300) return false;
        asked_ = 0;
        return true;
    }
private:
    volatile uint32_t asked_;                               // asked for by the DSI callback thread
    uint32_t seen_;
};

class KeysBack {
public:
    enum { kTwiceMs = 700 };
    enum Do { kPass, kSwallow, kShow, kHome, kShowHome, kLeave };
    KeysBack() : first_(0), waiting_(false), released_(false), nav_(false), media_(false), menuOurs_(false) {}
    // onScreen: the phone has the controller. may: a phone is there, the driver left its picture, and nothing of the car's
    // (reverse gear, parking view, camera) has the screen.
    // MENU: phone = the menu app keeps it from iDrive. kHome: the phone's start screen; kShowHome: its picture first; kLeave:
    // iDrive has its main menu, the picture goes; kPass: as without all this.
    Do menu(bool down, uint32_t now, bool onScreen, bool may, bool phone) {
        waiting_ = false;                                   // MEDIA's pair
        if (!down) {
            const bool was = menuOurs_;
            menuOurs_ = false;
            twice_.release();
            return was ? kSwallow : kPass;
        }
        if (menuOurs_) return kSwallow;                     // a repeat
        const bool ours = phone && (onScreen || may);
        if (twice_.press(now, MenuTwice::kTwiceMs, ours)) { menuOurs_ = true; return onScreen ? kHome : kShowHome; }
        if (!ours || !twice_.pair()) return kPass;
        menuOurs_ = true;
        return kLeave;
    }
    Do key(const char* what, bool down, uint32_t now, bool onScreen, bool may) {
        if (down) twice_.other();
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
    bool waiting_, released_, nav_, media_, menuOurs_;
    MenuTwice twice_;
};
}  // namespace nbt
#endif
