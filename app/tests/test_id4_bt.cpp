// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the iDrive 4 Bluetooth start (id4_bt.hpp). The hotspot replies were recorded on the unit; the Bluetooth
// messages are built from the parameter lists in its libraries. The whole sequence runs in tests/test_id4_bt_run.sh.
#include "gcf_client.hpp"
#include "id4_bt.hpp"
#include "wireless_setup.hpp"

#include <stdio.h>
#include <string.h>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static void pureTests() {
    const std::string ssid = "RESP me:7 NWS_IEEE80211_getSSID interface='uap0' ssid='Marvell Micro AP' result=0;";
    std::string v;
    CHECK(nbt::gcfField(ssid, "ssid", v) && v == "'Marvell Micro AP'");
    CHECK(nbt::id4Int("RESP me:9 NWS_IEEE80211_getChannel interface='uap0' channel=6 result=0;", "channel") == 6);
    CHECK(nbt::id4Int("RESP me:9 NWS_IEEE80211_getChannel interface='uap0' channel=6 result=2004;", "channel") == -1);
    CHECK(nbt::id4Int("", "channel") == -1);
    // an answer to an earlier call is not this one's; one without a number is
    CHECK(nbt::gcfAnswers("RESP me_1:8 BSS_USPP_Connect error=BSS_USPP_OK;", "me_1", "8", "BSS_USPP_Connect"));
    CHECK(!nbt::gcfAnswers("RESP me_1:7 BSS_USPP_Connect error=BSS_USPP_ERROR_DEFAULT;", "me_1", "8", "BSS_USPP_Connect"));
    CHECK(!nbt::gcfAnswers("RESP me_1:80 BSS_USPP_Connect error=BSS_USPP_OK;", "me_1", "8", "BSS_USPP_Connect"));
    CHECK(nbt::gcfAnswers("RESP me_1 BSS_USPP_Connect error=BSS_USPP_OK;", "me_1", "8", "BSS_USPP_Connect"));
    CHECK(!nbt::gcfAnswers("EVNT me_1 NAME=BSS_USPP_Connect;", "me_1", "8", "BSS_USPP_Connect"));
    CHECK(!nbt::gcfAnswers("CALL me_1:8 BSS_USPP_Connect ;", "me_1", "8", "BSS_USPP_Connect"));
    // a name or password with a ' of its own is cut off
    CHECK(nbt::gcfWhole(ssid, "ssid") && nbt::gcfWhole("RESP me:7 X ssid='BMW 1';", "ssid"));
    CHECK(!nbt::gcfWhole("RESP me:7 X ssid='Tom's BMW' result=0;", "ssid") && !nbt::gcfWhole("RESP me:7 X ssid='Boys' car' result=0;", "ssid"));
    CHECK(!nbt::gcfWhole("RESP me:7 X result=0;", "ssid"));
    CHECK(nbt::gcfWhole("RESP me:7 X keylist={ 'a=b c' } keyindex=0 result=0;", "keylist") && nbt::gcfWhole("RESP me:7 X keylist={  } keyindex=0 result=2036;", "keylist"));
    CHECK(nbt::gcfWhole("RESP me:7 X keylist={ 'a', 'b' } result=0;", "keylist") && !nbt::gcfWhole("RESP me:7 X keylist={ 'Tom's' } keyindex=0 result=0;", "keylist"));
    nbt::Id4Ap a1, a2;
    a1.ssid = v; a1.broadcast = 1; a1.channel = 6; a1.encryption = 0; a1.dhcp = 2;
    CHECK(nbt::id4ApFromText(nbt::id4ApText(a1), a2) && nbt::id4ApText(a1) == nbt::id4ApText(a2) && a2.ssid == v && a2.dhcp == 2);
    a1.encryption = 5;   // a password there must be, or it could not be put back
    CHECK(!nbt::id4ApFromText(nbt::id4ApText(a1), a2));
    a1.keylist = "{ 'a=b c' }";
    CHECK(nbt::id4ApFromText(nbt::id4ApText(a1), a2) && a2.keylist == a1.keylist);
    a1.channel = -1;
    CHECK(!nbt::id4ApFromText(nbt::id4ApText(a1), a2));

    const std::string ap = "RESP me:2 X interfaceName='uap0' Passphrase='top secret' Channel=3 result=0;";
    CHECK(nbt::id4Mask(ap).find("top secret") == std::string::npos);
    CHECK(nbt::id4Mask(ap).find("Channel=3") != std::string::npos);
    CHECK(nbt::id4Mask("x keylist={ 'abc' } n=1;") == "x keylist=(hidden) n=1;");
    CHECK(nbt::id4Mask("x Passphrase='cut off") == "x Passphrase=(hidden)");

    // nbt-wifi's file as what the daemon reads; "" while anything is missing
    const std::string stick = nbt::id4StickCfgText("ssid=NBT Wi-Fi 05A8\nkey=abcdefgh23\nchannel=36\nbssid=02:ab:cd:00:05:a8\nend\n");
    CHECK(stick == nbt::id4ApCfgText("NBT Wi-Fi 05A8", "abcdefgh23") + "BSSID=02ABCD0005A8\n");
    CHECK(nbt::id4StickCfgText("").empty() && nbt::id4StickCfgText("ssid=a\nkey=abcdefgh23\n").empty());
    CHECK(nbt::id4StickCfgText("ssid=a\nkey=short\nbssid=02:ab:cd:00:05:a8\n").empty());
    CHECK(nbt::id4StickCfgText("ssid=\nkey=abcdefgh23\nbssid=02:ab:cd:00:05:a8\n").empty());

    nbt::Id4Event ev;
    CHECK(nbt::id4ParseEvent("EVNT me NAME=BSS_GAP_SERVICE_REQUEST name='Phone' address='00:11:22:33:44:55' "
                             "service='AndroidAuto';", ev));
    CHECK(ev.name == "BSS_GAP_SERVICE_REQUEST" && ev.address == "00:11:22:33:44:55" && ev.service == "AndroidAuto");
    CHECK(!nbt::id4ParseEvent("RESP me:1 BSS_GAP_SERVICE_REQUEST;", ev));

    CHECK(nbt::id4BtOk("RESP me:1 BSS_GAP_SppUuidRegister error=BSS_GAP_ERROR_NONE;"));
    CHECK(!nbt::id4BtOk("RESP me:1 BSS_GAP_SppUuidRegister error=BSS_GAP_ERROR_DEFAULT;") && !nbt::id4BtOk(""));
    CHECK(nbt::id4BtOk("RESP me:1 BSS_USPP_Connect handle=3 result=BSS_USPP_OK;"));
    CHECK(!nbt::id4BtOk("RESP me:1 BSS_USPP_Connect handle=3 result=BSS_USPP_ERROR_DEFAULT;"));
    CHECK(nbt::id4BtOk("RESP me:1 BSS_USPP_Connect handle=3 error=BSS_USPP_OK;"));   // the form libbssservice describes
    CHECK(!nbt::id4BtOk("RESP me:1 BSS_USPP_Connect handle=3 error=BSS_USPP_ERROR_TIMEOUT;"));
    CHECK(!nbt::id4BtOk("RESP me:1 BSS_USPP_Connect handle=3;"));
    CHECK(strlen(NBT_ID4_INSTANCE) <= 11);

    // what we write is what the daemon reads
    FILE* f = fopen("t_id4_ap.cfg", "w");
    // the hotspot's name: BMW's own form, the digits from the car's Bluetooth name, else from the VIN
    CHECK(nbt::id4ApName("RESP me:16 BSS_GAP_LocalNameGet name='BMW 12345' error=BSS_GAP_ERROR_NONE;", "") == "Direct-BMW 12345");
    CHECK(nbt::id4ApName("RESP me:16 BSS_GAP_LocalNameGet name='My car' error=BSS_GAP_ERROR_NONE;", "XX12345") == "Direct-BMW 12345");
    {   // a name with a comma must not shift the lists; only connected phones count
        const std::string r = "RESP me:1 BSS_GAP_DeviceListGet name_list={ 'A, B', 'C' } address_list={ '02:AB:CD:00:04:10', '02:AB:CD:00:06:0B' } "
                              "connection_list={ BSS_GAP_CONNECTION_NOT_IN_RANGE, BSS_GAP_CONNECTION_SERVICE_CONNECTED } error=BSS_GAP_ERROR_NONE;";
        CHECK(nbt::id4List(r, "name_list").size() == 2 && nbt::id4List(r, "name_list")[0] == "A, B");
        CHECK(nbt::id4Connected(r).size() == 1 && nbt::id4Connected(r)[0] == "02:AB:CD:00:06:0B");
        CHECK(nbt::id4Connected("").empty() && nbt::id4List("x_list={  }", "x_list").empty());
        CHECK(nbt::id4IsIphone("service_list={ 'DID', '00000000-deca-fade-deca-deafdecacafe' }"));
        CHECK(nbt::id4IsIphone("service_list={ 'PAN_NAP', 'IAP', 'AVRCP' }"));
        CHECK(nbt::id4IapTaken("service_list={ 'PAN_NAP', 'IAP' } connection_state_list={ BSS_GAP_DISCONNECTED, BSS_GAP_CONNECTED }"));
        CHECK(!nbt::id4IapTaken("service_list={ 'PAN_NAP', 'IAP' } connection_state_list={ BSS_GAP_CONNECTED, BSS_GAP_DISCONNECTED }"));
        CHECK(!nbt::id4IapTaken("service_list={ 'DID' } connection_state_list={ BSS_GAP_CONNECTED }"));
        const std::vector<std::string> on = nbt::id4PhoneSound("service_list={ 'HFPGW', 'IAP', 'A2DP_SOURCE', 'HSPGW' } "
            "connection_state_list={ BSS_GAP_CONNECTED, BSS_GAP_CONNECTED, BSS_GAP_CONNECTED, BSS_GAP_DISCONNECTED }");
        CHECK(on.size() == 2 && on[0] == "HFPGW" && on[1] == "A2DP_SOURCE");
        CHECK(nbt::id4PhoneSound("service_list={ 'HFPGW' }").empty());
        CHECK(!nbt::id4IsIphone("service_list={ 'DID', '4DE17A00-52CB-11E6-BDF4-0800200C9A66' }"));
    }
    CHECK(nbt::id4ApName("", "") == "" && nbt::id4ApName("RESP a:1 X name='BMW 1\'345' error=0;", "") == "");
    CHECK(nbt::id4ApKeyOk("abcdefgh12345678") && !nbt::id4ApKeyOk("short") && !nbt::id4ApKeyOk("abcdefgh1234567\'"));
    if (f) { fputs(nbt::id4ApCfgText("Direct-BMW 12345", "abcdefgh").c_str(), f); fclose(f); }
    nbt::ApInfo a;
    CHECK(nbt::loadHotspotConfig("t_id4_ap.cfg", a) && a.ssid == "Direct-BMW 12345" && a.key == "abcdefgh" && a.security == 8);
    remove("t_id4_ap.cfg");
}

int main(int argc, char** argv) {
    if (argc > 1) return nbt::runId4BtCommand(argc, argv);   // tests/test_id4_bt_run.sh
    pureTests();
    printf(g_fail ? "test_id4_bt: %d FAILED\n" : "test_id4_bt: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
