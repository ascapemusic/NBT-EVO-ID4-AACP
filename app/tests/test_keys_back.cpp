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
    printf("test_keys_back OK\n");
    return 0;
}
