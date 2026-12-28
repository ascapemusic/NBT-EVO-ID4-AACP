// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test: src/usb_sticks.hpp (what the USB watchers of nbt-aad never take for a phone) is nbt-wifi's own list of sticks.
#include "usb_sticks.hpp"
#include "wifi/wifi_ids.h"

#include <stdio.h>
#include <set>

int main() {
    int bad = 0;
    std::set<uint32_t> ids;
    for (unsigned i = 0; i < sizeof(WIFI_STICKS) / sizeof(WIFI_STICKS[0]); ++i) {
        const wifi_stick_id& s = WIFI_STICKS[i];
        if (!s.vendor) continue;   // the end of the list
        ids.insert(s.vendor << 16 | s.product);
        if (!nbt::isWifiStick(s.vendor, s.product)) { printf("FAIL not in usb_sticks.hpp: %04x:%04x\n", s.vendor, s.product); ++bad; }
    }
    const unsigned n = sizeof(nbt::kWifiSticks) / sizeof(nbt::kWifiSticks[0]);
    for (unsigned i = 0; i < n; ++i) {
        if (!ids.count(nbt::kWifiSticks[i])) { printf("FAIL not one of nbt-wifi's: %08x\n", nbt::kWifiSticks[i]); ++bad; }
        if (i && nbt::kWifiSticks[i] <= nbt::kWifiSticks[i - 1]) { printf("FAIL not in order: %08x\n", nbt::kWifiSticks[i]); ++bad; }
    }
    // phones: Google (also as an accessory), Samsung, Apple; and a MediaTek phone, whose vendor also makes stick chips
    if (nbt::isWifiStick(0x18d1, 0x4ee1) || nbt::isWifiStick(0x18d1, 0x2d00) || nbt::isWifiStick(0x04e8, 0x6860) ||
        nbt::isWifiStick(0x05ac, 0x12a8) || nbt::isWifiStick(0x0e8d, 0x2008)) { printf("FAIL a phone is taken for a stick\n"); ++bad; }
    if (bad) return 1;
    printf("test_usb_sticks OK (%u sticks)\n", n);
    return 0;
}
