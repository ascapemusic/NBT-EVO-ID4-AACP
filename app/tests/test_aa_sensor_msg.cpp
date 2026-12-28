// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for src/aa_sensor_msg.hpp: the GPS_SATELLITE event, field 21 of the batch, {1: used}.
#include "aa_sensor_msg.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main() {
    std::vector<uint8_t> ev(100, 0xEE);          // what the buffer held goes
    nbt::buildSatelliteEvent(7, ev);
    const uint8_t want[] = { 0x80, 0x03, 0xAA, 0x01, 0x02, 0x08, 0x07 };
    assert(ev.size() == sizeof(want) && memcmp(&ev[0], want, sizeof(want)) == 0);
    // Zero is written, not left out: the field is required.
    nbt::buildSatelliteEvent(0, ev);
    assert(ev.size() == sizeof(want) && ev[5] == 0x08 && ev[6] == 0x00);
    printf("test_aa_sensor_msg OK\n");
    return 0;
}
