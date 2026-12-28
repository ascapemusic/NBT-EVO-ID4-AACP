// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_PHONE_SCAN_HPP
#define NBT_PHONE_SCAN_HPP

// Which addresses the outbound phone search (NBT_WIRELESS=0, TcpServer::connectorLoop) tries. The phone runs Android
// Auto's own "Start head unit server" and the car connects to it, so no Bluetooth service, no Wi-Fi details for the
// phone and no change to the car's packet filter are needed: pf.conf lets 172.16.222/24 out on uap0 and keeps state.
// iDrive 4 numbers its hotspot 172.16.222.1, iDrive 6 uses 172.16.224.1, so the interface is asked.

#include "alt_wifi.hpp"
#include <stdlib.h>
#include <string>
#include <vector>

namespace nbt {

static const char* const kPhoneScanDefaultPrefix = "172.16.224.";   // the interface has no address, or cannot be read

// The phones `arp -an` lists under `prefix` ("172.16.222."): "? (172.16.222.20) at 00:11:22:33:44:55 on uap0".
// Entries without a hardware address (nobody answered) and the car's own address are left out.
inline std::vector<std::string> phonesFromArp(const std::string& arp, const std::string& prefix, const std::string& own) {
    std::vector<std::string> out;
    if (prefix.empty()) return out;
    size_t pos = 0;
    while (pos < arp.size()) {
        size_t end = arp.find('\n', pos);
        if (end == std::string::npos) end = arp.size();
        const std::string line = arp.substr(pos, end - pos);
        pos = end + 1;
        const size_t open = line.find('(');
        const size_t shut = line.find(')', open == std::string::npos ? 0 : open);
        if (open == std::string::npos || shut == std::string::npos) continue;
        const std::string ip = line.substr(open + 1, shut - open - 1);
        if (ip.compare(0, prefix.size(), prefix) != 0 || ip == own) continue;
        const std::string last = ip.substr(prefix.size());
        if (last.empty() || last.size() > 3 || last.find_first_not_of("0123456789") != std::string::npos) continue;
        const int n = atoi(last.c_str());
        if (n < 1 || n > 254) continue;
        if (line.find("incomplete", shut) != std::string::npos || line.find(':', shut) == std::string::npos) continue;
        bool dup = false;
        for (size_t i = 0; i < out.size(); ++i) dup = dup || out[i] == ip;
        if (!dup) out.push_back(ip);
    }
    return out;
}

} // namespace nbt

#endif // NBT_PHONE_SCAN_HPP
