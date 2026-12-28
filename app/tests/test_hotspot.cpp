// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for hotspot.hpp: the hotspot's address, who may connect, and the end of the VIN. All values are made up.
#include "hotspot.hpp"
#include "log_privacy.hpp"

#include <assert.h>
#include <stdio.h>

using namespace nbt;

static unsigned ip(const char* s) { struct in_addr a; assert(inet_aton(s, &a)); return ntohl(a.s_addr); }

static void testAddress() {
    std::string a;
    assert(parseIfconfigIpv4("uap0: flags=8843<UP,BROADCAST,RUNNING> mtu 1500\n\taddress: 02:ab:cd:00:00:01\n"
                             "\tinet 172.16.222.1 netmask 0xffffff00 broadcast 172.16.222.255\n", a) && a == "172.16.222.1");
    assert(parseIfconfigIpv4("\tinet 0.0.0.0 netmask 0xff000000\n\tinet 10.0.0.1 netmask 0xffffff00\n", a) && a == "10.0.0.1");
    a = "kept";
    assert(!parseIfconfigIpv4("uap0: flags=8802\n\tinet6 fe80::1 prefixlen 64\n", a) && !parseIfconfigIpv4("", a) && a == "kept");
    assert(subnetPrefix24("172.16.222.1") == "172.16.222.");
    assert(subnetPrefix24("").empty() && subnetPrefix24(NULL).empty() && subnetPrefix24("uap0").empty());

    unsetenv("NBT_AP_IF"); unsetenv("NBT_AP_IP");
    assert(std::string(hotspotIf()) == "uap0" && std::string(hotspotIp()) == "172.16.222.1");
    setenv("NBT_AP_IF", "uap1", 1); setenv("NBT_AP_IP", "172.16.230.1", 1);
    assert(std::string(hotspotIf()) == "uap1" && std::string(hotspotIp()) == "172.16.230.1");
}

static void testPeer() {
    const unsigned net = ip("172.16.222.1");
    assert(peerAllowed(ip("172.16.222.20"), net, ip("172.16.222.1")));
    assert(!peerAllowed(ip("192.168.1.20"), net, ip("192.168.1.1")));       // Ethernet
    assert(!peerAllowed(ip("127.0.0.1"), net, ip("127.0.0.1")));
    // The hotspot's address is not known: the network the connection came in on, but never loopback.
    assert(peerAllowed(ip("172.16.222.20"), 0, ip("172.16.222.1")));
    assert(!peerAllowed(ip("172.16.223.20"), 0, ip("172.16.222.1")));
    assert(!peerAllowed(ip("127.0.0.1"), 0, ip("127.0.0.1")) && !peerAllowed(ip("172.16.222.20"), 0, 0));
    // Over a USB Wi-Fi stick: only nbt-wifi, over loopback; nobody on the car's own networks.
    assert(!stickEnabled());
    setenv("NBT_AA_STICK", "1", 1);
    assert(stickEnabled() && peerAllowed(ip("127.0.0.1"), net, ip("127.0.0.1")) && peerAllowed(ip("127.0.0.1"), 0, ip("127.0.0.1")));
    assert(!peerAllowed(ip("172.16.222.20"), net, ip("172.16.222.1")) && !peerAllowed(ip("127.0.0.1"), 0, ip("172.16.222.1")));
    assert(!peerAllowed(ip("192.168.105.10"), 0, ip("192.168.105.1")));
    unsetenv("NBT_AA_STICK");
}

static void testVin() {
    std::string t;
    // The most frequent record wins; I, O and Q are in no VIN.
    const std::string rec = std::string("\0x\1AB12345\1", 11) + std::string("..\1CD67890\1", 11) + std::string("\1CD67890\1", 9);
    assert(vinTailFromSwt(rec, t) && t == "CD67890");
    assert(!vinTailFromSwt("\1AB1234I\1", t) && !vinTailFromSwt("\1AB1234\1", t) && !vinTailFromSwt("", t));
    // Exactly 17 characters, the last one in the file.
    assert(vinFromBlob("x WBA1A11111A111111 y WBA2B22222B222222", t) && t == "WBA2B22222B222222");
    assert(!vinFromBlob("WBA1A11111A1111112", t) && !vinFromBlob("WBA1A11111A11111", t) && !vinFromBlob("WBA1A11111A111111o", t));
    setenv("NBT_VIN", "ab12345", 1);
    assert(vinTail(t) && t == "AB12345");
    unsetenv("NBT_VIN");
}

static void testLogs() {   // the end of the VIN stays out of the logs
    unsetenv("NBT_VERBOSE");
    assert(logName("Direct-BMW 12345") == "Direct-BMW *****" && logName("ssid='BMW12345 CarPlay' x") == "ssid='BMW***** CarPlay' x");
    assert(logName("MINI A1234") == "MINI *****" && logName("a BMW 12345, BMW 12345") == "a BMW *****, BMW *****");
    assert(logName("BMW") == "BMW" && logName("BMW 1234") == "BMW 1234" && logName("BMW 123456") == "BMW 123456" && logName("").empty());
    assert(logName("BMW HOTEL") == "BMW HOTEL" && logName("NBT Wi-Fi 12AB") == "NBT Wi-Fi 12AB");
    assert(logRoad("Main St") == "(hidden)" && logRoad("").empty());
}

int main() {
    testLogs();
    testAddress();
    testPeer();
    testVin();
    printf("test_hotspot OK\n");
    return 0;
}
