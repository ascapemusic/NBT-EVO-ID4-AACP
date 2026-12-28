// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Wireless Android Auto start on iDrive 4: `nbt-aad --id4-bt probe|run|restore`, a process of its own.
//
// iDrive 4 has no CarPlay hotspot and no /dev/btspp* node. Its connection services do have the calls for both, over
// the GCF router (/dev/scp_pss, gcf_client.hpp):
//   BSS_GAP_SppUuidRegister   announces the Android Auto service to paired phones
//   BSS_GAP_SERVICE_REQUEST   event: a phone wants to open it. Connectivity refuses every service it does not know, so
//                             we accept as soon as the event is here
//   BSS_USPP_Connect          accepts; the link becomes /dev/<instance>, a name we choose (11 characters at most).
//                             BSS_GAP_ServiceConnect is the official way to it, and too slow against Connectivity
//   NWS_IEEE80211_*, NWS_DHCP_setMode   the hotspot on uap0. Wlan_ConnMngr, the layer above, is of no use: on the unit its
//                             interface list is empty and it does not answer for uap0
// The daemon then does the rest, with NBT_BTSPP_DEV=/dev/<instance> and NBT_AP_CFG=<our file>.
//
// probe    asks only, changes nothing
// run      hotspot with our own name and password, service, accept; on SIGTERM everything is put back
// carplay  wireless CarPlay's Bluetooth link, next to `run` in a process of its own: waits for run's hotspot, writes
//          nbt-carplay's settings, and gets the iAP2 link to an iPhone, called by us or by the phone (see runCarplay)
// sound    CarPlay by cable with its own sound: only closes the car's hands-free and music links to that iPhone meanwhile
// restore  puts the hotspot back from the copy `run` keeps in RAM (after a run that was killed)
#ifndef ID4_BT_HPP
#define ID4_BT_HPP

#include "gcf_client.hpp"

#include <string>
#include <vector>

namespace nbt {

#define NBT_ID4_INSTANCE "nbtaa0"

#define NBT_ID4_CARPLAY_INSTANCE "nbtcp0"

int runId4BtCommand(int argc, char** argv);

// ---- pure parts (host-tested, tests/test_id4_bt.cpp) --------------------------------------------------------

// The text with every value that is a password replaced, for the log.
std::string id4Mask(const std::string& msg);

struct Id4Event {
    std::string name, address, service;
};
// "EVNT <dest> NAME=<event> key='..' ...;" -> its name and, when there, address and service.
bool id4ParseEvent(const std::string& msg, Id4Event& ev);

// NWS_IEEE80211_setEncryptionMode (libnetworkingservice.so): 0 open, 1 and 2 WEP, 3 WPA with TKIP, 4 WPA with CCMP,
// 5 WPA2 with CCMP, 6 both. The call sets authentication, key management and cipher to match.
#define NBT_ID4_WPA2 5

// The car's hotspot settings that `run` changes. Texts are kept as the car wrote them, quotes included.
struct Id4Ap {
    std::string ssid, keylist;   // keylist empty: an open network has none
    int broadcast, channel, encryption, dhcp;
    Id4Ap() : broadcast(-1), channel(-1), encryption(-1), dhcp(-1) {}
};
// One "key=value" per line, and back. False if something is missing.
std::string id4ApText(const Id4Ap& ap);
bool id4ApFromText(const std::string& text, Id4Ap& ap);

// Number `key` of a reply with result=0, else -1.
int id4Int(const std::string& reply, const char* key);

// 'BSS_GAP_ERROR_NONE' of a Bluetooth reply, or 'BSS_USPP_OK' of its serial service.
bool id4BtOk(const std::string& reply);

// The hotspot's name, as BMW names its own: "Direct-BMW " + the last five of the VIN. They come from the car's Bluetooth
// name ("BMW 12345", BSS_GAP_LocalNameGet), else from vinTail (hotspot.hpp). "" if neither has them.
std::string id4ApName(const std::string& localNameReply, const std::string& vinTail);
// A new password: 16 characters from random bytes, without 0/O/1/l/I so that it can be typed on a phone.
std::string id4NewApKey(const unsigned char* raw, size_t n);
// A password kept from an earlier start: 16 to 63 letters and digits.
bool id4ApKeyOk(const std::string& key);

// The items of a list field: "key={ 'a', B }" -> a, B (quotes off).
std::vector<std::string> id4List(const std::string& reply, const char* key);
// Addresses of the phones that are connected right now, from BSS_GAP_DeviceListGet's answer.
std::vector<std::string> id4Connected(const std::string& reply);
// The iPhone's own iAP2 service is in a BSS_GAP_ServiceListGet answer.
bool id4IsIphone(const std::string& reply);
bool id4IapTaken(const std::string& reply);   // ... and BMW's music program has its iAP2 link
// The connected services with which the car itself would play the phone's calls and music (HFP, HSP, A2DP).
std::vector<std::string> id4PhoneSound(const std::string& reply);

// What the daemon reads through NBT_AP_CFG (wireless_setup.hpp loadCarPlayApConfig).
std::string id4ApCfgText(const std::string& ssid, const std::string& pass);
// the same of nbt-wifi's file (lines ssid= key= bssid=, a USB Wi-Fi stick's network), with BSSID=. "": not whole
std::string id4StickCfgText(const std::string& ap);

} // namespace nbt

#endif // ID4_BT_HPP
