// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef AA_SENSOR_MSG_HPP
#define AA_SENSOR_MSG_HPP

// Android Auto sensor channel: the GPS_SATELLITE event. Pure: host-tested in tests/test_aa_sensor_msg.cpp.

#include "aa_proto.hpp"

#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace nbt {

// The integration guide asks for this sensor with or without a fix and with no silent periods, so it is sent on a timer.
const uint32_t kSatelliteSendEveryMs = 1000;

enum { AA_MSG_SENSOR_EVENT = 0x8003 };

// Plain SensorEventIndication (0x8003) with one GpsSatelliteData (SensorBatch field 21): {1: used}, the only field the message
// requires. Field 1 is the number used and field 2 the number in view: Android Auto 17.9 reads at most
// field 2 per-satellite entries, and those include satellites not in use. Field 2 is optional and left out, as nothing in
// that app reads this sensor. Per-satellite entries need an in-use flag the car's list does not have.
inline void buildSatelliteEvent(uint32_t used, std::vector<uint8_t>& out) {
    enum { F_GPS_SATELLITE = 21 };
    enum { F_USED = 1 };
    proto::ProtoWriter satellites;
    satellites.unsignedInteger(F_USED, used);
    proto::ProtoWriter event(AA_MSG_SENSOR_EVENT);
    event.message(F_GPS_SATELLITE, satellites);
    out = event.bytes();
}

} // namespace nbt

#endif
