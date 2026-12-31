// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test of src/keys_back.hpp: NAV and MEDIA twice bring the phone's picture back from iDrive's screens.
#undef NDEBUG
#include "keys_back.hpp"
#include <assert.h>
#include <stdio.h>
typedef nbt::KeysBack K;
int main() {
    {   K k;                                                                    // NAV on iDrive's screens
        assert(k.key("NAV", true, 1000, false, true) == K::kShow);
        assert(k.key("NAV", true, 1100, true, false) == K::kSwallow);           // held, the picture is there by now
        assert(k.key("NAV", false, 1200, true, false) == K::kSwallow);          // its release is not the phone's
        assert(k.key("NAV", true, 2000, true, false) == K::kPass);              // now it is the phone's key
        assert(k.key("NAV", false, 2100, true, false) == K::kPass);
        assert(k.key("NAV", true, 3000, false, false) == K::kPass);             // no phone, camera, the row says iDrive
        assert(k.key("NAV", false, 3100, false, true) == K::kPass); }
    {   K k;                                                                    // MEDIA once: iDrive's. Twice: the phone
        assert(k.key("MEDIA", true, 1000, false, true) == K::kPass && k.key("MEDIA", false, 1100, false, true) == K::kPass);
        assert(k.key("MEDIA", true, 1700, false, true) == K::kShow && k.key("MEDIA", false, 1800, true, false) == K::kSwallow);
        assert(k.key("MEDIA", true, 1900, true, false) == K::kPass);            // the phone's: Now Playing
        assert(k.key("MEDIA", false, 2000, true, false) == K::kPass);
        assert(k.key("MEDIA", true, 2200, false, true) == K::kPass); }          // first one was in the picture: no pair
    {   K k;                                                                    // too slow; then the late one is a first one
        k.key("MEDIA", true, 1000, false, true); k.key("MEDIA", false, 1050, false, true);
        assert(k.key("MEDIA", true, 1701, false, true) == K::kPass); k.key("MEDIA", false, 1750, false, true);
        assert(k.key("MEDIA", true, 2300, false, true) == K::kShow); }
    {   K k;                                                                    // held (repeats without a release): no pair
        k.key("MEDIA", true, 1000, false, true);
        assert(k.key("MEDIA", true, 1300, false, true) == K::kPass && k.key("MEDIA", true, 1600, false, true) == K::kPass); }
    {   K k;                                                                    // another key in between
        k.key("MEDIA", true, 1000, false, true); k.key("MEDIA", false, 1050, false, true); k.key("PUSH", true, 1100, false, true);
        assert(k.key("MEDIA", true, 1300, false, true) == K::kPass); }
    {   K k;                                                                    // a pair with no phone, and over the clock's wrap
        k.key("MEDIA", true, 1000, false, false); k.key("MEDIA", false, 1050, false, false);
        assert(k.key("MEDIA", true, 1300, false, false) == K::kPass); k.key("MEDIA", false, 1310, false, false);
        K w;
        w.key("MEDIA", true, 0xffffff00u, false, true); w.key("MEDIA", false, 0xffffff40u, false, true);
        assert(w.key("MEDIA", true, 0x100u, false, true) == K::kShow);
        assert(w.key(0, true, 1, false, true) == K::kPass && w.key("MAP", true, 1, false, true) == K::kPass); }
    // MENU, with the menu app keeping it from iDrive
    {   K k;                                                                    // in the phone's picture: once, its start screen
        assert(k.menu(true, 1000, true, false, true) == K::kHome && k.menu(true, 1200, true, false, true) == K::kSwallow);
        assert(k.menu(false, 1300, true, false, true) == K::kSwallow);
        assert(k.menu(true, 1701, true, false, true) == K::kHome && k.menu(false, 1750, true, false, true) == K::kSwallow);   // too slow for a pair
        assert(k.menu(true, 2000, true, false, true) == K::kLeave && k.menu(false, 2050, true, false, true) == K::kSwallow);
        assert(k.menu(true, 2300, false, true, true) == K::kLeave && k.menu(false, 2350, false, true, true) == K::kSwallow);  // a third one right after
        assert(k.menu(true, 2900, false, true, true) == K::kShowHome && k.menu(false, 2950, true, false, true) == K::kSwallow); }
    {   K k;                                                                    // from iDrive's screens, then at once back
        assert(k.menu(true, 1000, false, true, true) == K::kShowHome && k.menu(false, 1100, true, false, true) == K::kSwallow);
        assert(k.menu(true, 1500, true, false, true) == K::kLeave && k.menu(false, 1600, false, true, true) == K::kSwallow); }
    {   K k;                                                                    // another key in between: no pair
        k.menu(true, 1000, true, false, true); k.menu(false, 1050, true, false, true); k.key("BACK", true, 1100, true, false);
        assert(k.menu(true, 1300, true, false, true) == K::kHome); }
    {   K k;                                                                    // the row says iDrive, no hold, no phone, camera: as before
        assert(k.menu(true, 1000, true, false, false) == K::kPass && k.menu(false, 1050, true, false, false) == K::kPass);
        assert(k.menu(true, 1300, true, false, false) == K::kPass && k.menu(false, 1350, true, false, false) == K::kPass);
        assert(k.menu(true, 1500, false, false, true) == K::kPass && k.menu(false, 1550, false, false, true) == K::kPass); }
    {   nbt::MenuTwice m;                                                       // the key hold's side: a press of iDrive's stays its own
        assert(!m.press(1000, 800, false) && !m.press(1500, 800, true)); m.release();
        assert(m.press(2000, 800, true)); m.release();
        assert(!m.press(2790, 800, true) && !m.press(9000, 800, true)); m.release();   // the second one, held for long
        assert(m.press(9100, 800, true)); m.release();
        nbt::MenuTwice w; assert(w.press(0xffffff00u, 800, true)); w.release(); assert(!w.press(0x100u, 800, true)); }
    {   nbt::HomeLater h;
        assert(!h.due(1000, true)); h.ask(1000);
        assert(!h.due(1100, false) && !h.due(1500, true) && !h.due(1700, true) && h.due(1802, true) && !h.due(2000, true));
        h.ask(3000); assert(!h.due(3100, true) && !h.due(3300, false) && !h.due(3500, true) && h.due(3801, true));   // it went again
        h.ask(5000); h.drop(); assert(!h.due(5100, true) && !h.due(5500, true));
        h.ask(6000); assert(!h.due(11000, false) && !h.due(12100, true) && !h.due(12500, true)); }                  // too late
    // which keys leave the phone's picture: RADIO (COM) and OPTIONS always, the others only while they are iDrive's
    for (int phone = 0; phone < 2; ++phone) {
        assert(nbt::keyOpensIdrive("COM", phone != 0) && nbt::keyOpensIdrive("OPTIONS", phone != 0));
        assert(nbt::keyOpensIdrive("MEDIA", phone != 0) == !phone && nbt::keyOpensIdrive("NAV", phone != 0) == !phone && nbt::keyOpensIdrive("MAP", phone != 0) == !phone);
        assert(!nbt::keyOpensIdrive("BACK", phone != 0) && !nbt::keyOpensIdrive("PUSH", phone != 0) && !nbt::keyOpensIdrive(NULL, phone != 0)); }
    printf("test_keys_back OK\n");
    return 0;
}
