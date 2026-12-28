// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef SDR_BUILDER_HPP
#define SDR_BUILDER_HPP

#include "aa_manifest.hpp"
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>

namespace nbt {

// The car's Bluetooth adapter address in the form the phone wants it: "AA:BB:CC:DD:EE:FF". Accepts ':' / '-' /
// no separators and any case, ignores whitespace; anything else (wrong length, a stray character) returns false
// and leaves *out empty, so a typo can never be advertised as the car's adapter. Pure, host-tested
// (tests/test_bt_addr.cpp). Needed because call audio is Bluetooth HFP, never an AA channel (see SdrIdentity).
bool parseBtAddress(const char* s, std::string* out);

// The head unit's own adapter address, read from the car. The Connectivity stack keeps it in a plain text file that it
// declares itself - `Bluetooth.BT_ADDR_FILE` in <root>/var/opt/conn/pss_config.cfg - and rewrites at every start from the
// chip, so it is the address the car actually uses, not a setting. The config's
// path is tried first, then the known locations. false (and *addr empty) when the car has none we can read.
// `source` (optional) gets the path that answered; `root` (tests only) is prefixed to every path.
bool huBtAddress(std::string* addr, std::string* source, const char* root = 0);

// Pure (host-tested): the path in a `Bluetooth.BT_ADDR_FILE = <path>` line of pss_config.cfg; false when the key is
// absent or its value is not absolute. Separated from the reading so spaces, CRLF and trailing text are covered
// without a car.
bool btAddrPathFromConfig(const char* cfg, char* out, size_t n);

// The manifest a session sends: what Google's Desktop Head Unit advertises, with `id` as its identity, made to fit this
// car: its sensors, the 1280x480 screen, no media audio sink (music comes over Bluetooth), and a Bluetooth channel when
// id.btAdapterAddress is set. Environment: NBT_DRIVER_SIDE, NBT_VID_DPI.
ServiceDiscovery sessionManifest(const SdrIdentity& id);

// The manifest as ServiceDiscoveryResponse protobuf, without the message id.
std::vector<uint8_t> serializeManifest(const ServiceDiscovery& manifest);

} // namespace nbt

#endif
