// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "phone_scan.hpp"
#include <stdio.h>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    const std::string arp =
        "? (160.48.199.97) at 02:ab:cd:00:00:01 on vlan73\n"
        "? (172.16.222.1) at 02:ab:cd:00:02:01 on uap0\n"
        "? (172.16.222.33) at (incomplete) on uap0\n"
        "? (172.16.222.20) at 02:11:22:33:44:55 on uap0\n"
        "? (172.16.222.20) at 02:11:22:33:44:55 on uap0\n"
        "? (172.16.222.255) at ff:ff:ff:ff:ff:ff on uap0\n"
        "nonsense (172.16.222.\n"
        "? (172.16.222.107) at 02:11:22:33:44:66 on uap0";   // no newline at the end
    std::vector<std::string> p = nbt::phonesFromArp(arp, "172.16.222.", "172.16.222.1");
    CHECK(p.size() == 2);
    CHECK(p.size() == 2 && p[0] == "172.16.222.20" && p[1] == "172.16.222.107");
    CHECK(nbt::phonesFromArp(arp, "172.16.224.", "172.16.224.1").empty());
    CHECK(nbt::phonesFromArp(arp, "", "").empty());
    CHECK(nbt::phonesFromArp("", "172.16.222.", "172.16.222.1").empty());
    printf(g_fail ? "test_phone_scan: %d FAILED\n" : "test_phone_scan: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
