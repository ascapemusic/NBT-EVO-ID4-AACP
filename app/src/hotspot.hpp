// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_HOTSPOT_HPP
#define NBT_HOTSPOT_HPP

// The car's Wi-Fi hotspot as nbt-aad needs it: its interface and address, who may connect, and the end of the VIN for its
// name. --id4-bt switches it on (id4_bt.hpp).

#include <arpa/inet.h>
#include <ctype.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

namespace nbt {

inline std::string trimText(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}

inline bool readWholeFile(const char* path, std::string& out) {
    out.clear();
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char buf[512];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

// The hotspot's interface and address. aa.sh sets both.
inline const char* hotspotIf() {
    const char* e = getenv("NBT_AP_IF");
    return e && *e ? e : "uap0";
}
inline const char* hotspotIp() {
    const char* e = getenv("NBT_AP_IP");
    return e && *e ? e : "172.16.222.1";
}

// Over a USB Wi-Fi stick instead of the hotspot (aa.sh: Connection = Wi-Fi adapter): the phone's connection ends in nbt-wifi,
// which hands it on to us over loopback. Nothing else may connect then.
inline bool stickEnabled() {
    const char* e = getenv("NBT_AA_STICK");
    return e && *e == '1';
}

// The interface's own IPv4 address (`ifconfig <if>` -> "inet 172.16.222.1 netmask ...").
inline bool parseIfconfigIpv4(const std::string& text, std::string& ip) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = trimText(text.substr(pos, e - pos));
        pos = e + 1;
        if (line.compare(0, 5, "inet ") != 0 && line.compare(0, 5, "inet\t") != 0) continue;
        std::string v = trimText(line.substr(5));
        size_t sp = v.find_first_of(" \t");
        if (sp != std::string::npos) v = v.substr(0, sp);
        if (v.empty() || v.compare(0, 7, "0.0.0.0") == 0) continue;
        ip = v;
        return true;
    }
    return false;
}

inline bool interfaceIpv4(const char* ifname, std::string& ip) {
    if (!ifname || !*ifname) return false;
    char cmd[96];
    snprintf(cmd, sizeof(cmd), "/sbin/ifconfig %s", ifname);
    FILE* p = popen(cmd, "r");
    if (!p) return false;
    std::string text;
    char line[512];
    while (fgets(line, sizeof(line), p)) text += line;
    pclose(p);
    return parseIfconfigIpv4(text, ip);
}

// Same /24? (host order)
inline bool sameSubnet(unsigned a, unsigned b) { return (a & 0xffffff00u) == (b & 0xffffff00u); }

// "172.16.222.1" -> "172.16.222.": the /24 of an address as it starts in an `arp -an` line. Empty when ip is not an
// IPv4 address.
inline std::string subnetPrefix24(const char* ip) {
    struct in_addr a;
    if (!ip || !*ip || !inet_aton(ip, &a)) return std::string();
    const unsigned h = ntohl(a.s_addr);
    char b[20];
    snprintf(b, sizeof(b), "%u.%u.%u.", (h >> 24) & 255u, (h >> 16) & 255u, (h >> 8) & 255u);
    return b;
}

// May this phone connect? It has to be on the hotspot's network (`hotspotNet`, host order, 0: not known), or, when that is
// not known, on the network of the address the connection arrived on. A client on Ethernet, USB or OBD is refused, and
// loopback is never a phone.
inline bool peerAllowed(unsigned peer, unsigned hotspotNet, unsigned local) {
    if (stickEnabled()) return peer == 0x7f000001u && local == 0x7f000001u;
    if (hotspotNet) return sameSubnet(peer, hotspotNet);
    if ((local & 0xff000000u) == 0x7f000000u || (peer & 0xff000000u) == 0x7f000000u || local == 0) return false;
    return sameSubnet(peer, local);
}

// ---- the end of the VIN, for the hotspot's name ------------------------------------------------------------------------
// Read on the car only, never sent anywhere:
//   NBT_VIN                      the whole VIN (or at least its last 5), set by hand
//   the software-update records  the last 7 per record, "\x01<7 chars>\x01"
//   /var/opt/nav/vin.bin         the last 7, raw (cars with navigation)
//   hu-jacinto's coding records  the full VIN
inline bool vinChar(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z' && c != 'I' && c != 'O' && c != 'Q');
}
// The software-update records' VIN tail: every "\x01" + 7 VIN chars + "\x01"; the most frequent wins.
inline bool vinTailFromSwt(const std::string& b, std::string& tail) {
    std::vector<std::string> seen;
    std::vector<int> count;
    for (size_t i = 0; i + 8 < b.size(); ++i) {
        if (b[i] != '\x01' || b[i + 8] != '\x01') continue;
        bool ok = true;
        for (size_t k = 1; k <= 7 && ok; ++k) ok = vinChar(b[i + k]);
        if (!ok) continue;
        const std::string t = b.substr(i + 1, 7);
        size_t j = 0;
        while (j < seen.size() && seen[j] != t) ++j;
        if (j == seen.size()) { seen.push_back(t); count.push_back(0); }
        ++count[j];
    }
    int best = -1;
    for (size_t j = 0; j < seen.size(); ++j)
        if (best < 0 || count[j] > count[best]) best = (int)j;
    if (best < 0) return false;
    tail = seen[best];
    return true;
}
// A whole VIN in a blob: 17 VIN chars with no letter or digit on either side; the last one wins.
inline bool vinFromBlob(const std::string& b, std::string& vin) {
    bool found = false;
    size_t run = 0;
    for (size_t i = 0; i <= b.size(); ++i) {
        const bool v = i < b.size() && vinChar(b[i]);
        const bool alnum = i < b.size() && isalnum((unsigned char)b[i]);
        if (v) { ++run; continue; }
        if (run == 17 && !alnum) { vin = b.substr(i - 17, 17); found = true; }
        run = 0;
    }
    return found;
}
// The last characters of the VIN (at least 5).
inline bool vinTail(std::string& tail) {
    const char* e = getenv("NBT_VIN");
    if (e && strlen(e) >= 5) {
        tail.clear();
        for (const char* p = e; *p; ++p) tail.push_back((char)toupper((unsigned char)*p));
        return true;
    }
    static const char* const kSwt[] = {
        "/var/opt/sys/persistence/early/pers_NBTCarHUSwt", "/var/opt/sys/persistence/kiss/SWT",
        "/fs/sda1/opt/sys/persistence/early/pers_NBTCarHUSwt", "/fs/sda1/bkup.cs/SWT",
    };
    std::string text;
    for (size_t i = 0; i < sizeof(kSwt) / sizeof(kSwt[0]); ++i)
        if (readWholeFile(kSwt[i], text) && vinTailFromSwt(text, tail)) return true;
    if (readWholeFile("/var/opt/nav/vin.bin", text) && text.size() >= 7) {
        std::string t = text.substr(0, 7);
        bool ok = true;
        for (size_t k = 0; k < t.size() && ok; ++k) ok = vinChar(t[k]);
        if (ok) { tail = t; return true; }
    }
    return readWholeFile("/net/hu-jacinto/var/opt/sys/persistence/early/pers_NbtEvoJacintoDiagHUHighAppCodingController", text) &&
           vinFromBlob(text, tail);
}

} // namespace nbt

#endif
