#!/bin/bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# Host test: `--id4-bt probe|run|restore` from start to end against fake_sac.cpp instead of the car's router.
# Every way out has to leave the hotspot and the Bluetooth service as they were.
cd "$(dirname "$0")/.." || exit 1
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
: "${CXX:=g++}"
f="-std=gnu++0x -Wall -DNBT_HOST_TEST -Isrc -Iinclude -DNBT_ID4_RAM=\"$t\""
$CXX $f -o "$t/app" tests/test_id4_bt.cpp src/id4_bt.cpp src/wireless_setup.cpp src/gcf_client.cpp -ldl -lpthread || exit 1
$CXX $f -shared -fPIC -o "$t/libsac.so" tests/fake_sac.cpp src/gcf_client.cpp -ldl -lpthread || exit 1
echo | $CXX -shared -fPIC -x c++ - -o "$t/libtools_common.so" || exit 1
export LD_LIBRARY_PATH=$t FAKE_LOG=$t/calls
fails=0
check() { if eval "$2"; then :; else echo "FAIL: $1"; fails=$((fails+1)); fi; }
was="broadcast_on=1 channel=6 dhcp=2 encryption=0 keylist= rf_on=0 ssid='Marvell Micro AP' service=0"
same() { [ "$(cat "$t/calls.state")" = "$was" ] && [ ! -e "$t/nbt-aad-id4-ap.cfg" ] && [ ! -e "$t/nbt-aad-id4-ap.bak" ]; }
full() {   # run, wait until it is ready, stop
    rm -f "$t/calls"*; "$t/app" --id4-bt run > "$t/log" 2>&1 & p=$!
    for i in $(seq 50); do grep -q "): BSS_USPP_OK\|): BSS_GAP_ERROR_NONE" "$t/log" && break; sleep 0.1; done
    [ -n "$1" ] && eval "$1"
    kill -TERM $p; wait $p; rc=$?
}


# ---- Android Auto switched off and on while the hotspot stays (NBT_ID4_AA_FLAG: the file says on) ----
rm -f "$t/calls"* "$t/aa-on"
NBT_ID4_AA_FLAG=$t/aa-on "$t/app" --id4-bt run > "$t/log" 2>&1 & p=$!
for i in $(seq 50); do grep -q "ready: the hotspot is on, Android Auto is off" "$t/log" && break; sleep 0.1; done; sleep 1
check "Android Auto off: hotspot on, nothing announced, no phone taken" 'grep -q "rf_on=1" "$t/calls.state" && ! grep -q "SppUuidRegister\|USPP_Connect" "$t/calls"'
touch "$t/aa-on"; for i in $(seq 50); do grep -q "): BSS_USPP_OK" "$t/log" && break; sleep 0.1; done
check "switched on: announced and the phone taken" 'grep -q "switched on: announced" "$t/log" && grep -q "): BSS_USPP_OK" "$t/log"'
rm "$t/aa-on"; for i in $(seq 50); do grep -q "switched off: not" "$t/log" && break; sleep 0.1; done
check "switched off: link closed, service gone, hotspot still on" 'grep -q "switched off: not announced" "$t/log" && grep -q "^BSS_USPP_Disconnect handle=3" "$t/calls" && grep -q "rf_on=1" "$t/calls.state"'
kill -TERM $p; wait $p; rc=$?
check "and ends with the car as before" '[ $rc = 0 ] && same'
rm -f "$t/calls"*

# ---- wireless CarPlay's link (--id4-bt carplay): called by the iPhone, or called by us (i: BMW holds the link, as in the car) ----
g++ $f -DNBT_ID4_DEV="\"$t\"" -o "$t/cpapp" tests/test_id4_bt.cpp src/id4_bt.cpp src/wireless_setup.cpp src/gcf_client.cpp -ldl -lpthread || exit 1
for w in p a i s n; do
    rm -f "$t/calls"* "$t/nbtcp0"
    printf '[WiFi]\nSSID=Direct-BMW 12345\nPassphrase=abcdefgh12345678\nSecurityType=WPA2\n' > "$t/nbt-aad-id4-ap.cfg"
    srv=; [ $w = p ] && srv=1
    short=; [ $w = s ] && short=FAKE_SHORT=1; way=$w; [ $w = s ] && way=i
    env $short NBT_ID4_CP_SERVER=$srv FAKE_IPHONE=$way FAKE_NODE=$t/nbtcp0 "$t/cpapp" --id4-bt carplay > "$t/log" 2>&1 & p=$!
    for i in $(seq 200); do [ -e "$t/nbtcp0" ] && break; [ $w = n ] && [ "$(grep -c "did not work" "$t/log")" -ge 3 ] && break; sleep 0.1; done
    cp "$t/nbt-aad-id4-cp.cfg" "$t/cp" 2>/dev/null; mode=$(stat -c %a "$t/nbt-aad-id4-cp.cfg")
    if [ $w = i ]; then   # the session is up: the link goes back to BMW and nobody is called; the session over: called again
        sleep 3; check "no session yet: the link is kept" '! grep -q "link closed, for BMW" "$t/log"'
        printf "connected 12 1 0 0 0 carplay\n" > "$t/nbt-aad-state"
        for i in $(seq 100); do grep -q "BMW.s music link is back" "$t/log" && break; sleep 0.1; done
        check "CarPlay up: the link closed, BMW's connected again" 'grep -q "link closed, for BMW" "$t/log" && grep -q "^BSS_USPP_Disconnect handle=7" "$t/calls" && grep -q "music link is back, 0\.[0-9] s" "$t/log"'
        sleep 12; check "and left alone while CarPlay is up" '[ "$(grep -c "^BSS_USPP_Connect" "$t/calls")" = 1 ]'
        printf "idle 12 0 0 0 0 -\n" > "$t/nbt-aad-state"
        for i in $(seq 200); do [ "$(grep -c "took our call" "$t/log")" = 2 ] && break; sleep 0.1; done
        check "a session that ended soon after: the link is kept longer" 'grep -q "kept for 8 s" "$t/log"'
        printf "connected 12 1 0 0 0 carplay\n" > "$t/nbt-aad-state"
        sleep 4; check "... not closed at once this time" '[ "$(grep -c "link closed, for BMW" "$t/log")" = 1 ]'
        for i in $(seq 100); do [ "$(grep -c "link closed, for BMW" "$t/log")" = 2 ] && break; sleep 0.1; done
        check "... but after that time" '[ "$(grep -c "link closed, for BMW" "$t/log")" = 2 ]'
        rm -f "$t/nbt-aad-state"
    fi
    if [ $w = s ]; then   # CarPlay with its own sound and calls
        touch "$t/nbt-carplay-sound"; printf "connected 12 1 0 0 0 carplay\n" > "$t/nbt-aad-state"
        for i in $(seq 100); do [ "$(grep -c "link to the iPhone closed" "$t/log")" = 2 ] && break; sleep 0.1; done
        sleep 4; check "CarPlay has the sound: the car's hands-free and music links closed, once" '[ "$(grep -c "link to the iPhone closed (short form)" "$t/log")" = 2 ]'
        check "and the iPhone's link kept" '! grep -q "link closed, for BMW" "$t/log" && ! grep -q "^BSS_USPP_Disconnect" "$t/calls"'
        rm "$t/nbt-carplay-sound"; printf "idle 12 0 0 0 0 -\n" > "$t/nbt-aad-state"
        sleep 2; check "not at once after it" '! grep -q "service=.HFPGW" <(grep "^BSS_GAP_ServiceConnect" "$t/calls")'
        for i in $(seq 200); do [ "$(grep -c "the car has the iPhone's" "$t/log")" = 2 ] && break; sleep 0.1; done
        check "the session over: both come back" '[ "$(grep -c "the car has the iPhone.s" "$t/log")" = 2 ]'
        touch "$t/nbt-carplay-sound"; printf "connected 12 1 0 0 0 carplay\n" > "$t/nbt-aad-state"
        for i in $(seq 100); do [ "$(grep -c "link to the iPhone closed" "$t/log")" = 4 ] && break; sleep 0.1; done
        : > "$t/calls"
    fi
    sleep 0.6; kill -TERM $p; wait $p; rc=$?
    [ $w = s ] && check "stopped in the middle: given back on the way out" '[ "$(grep -c "^BSS_GAP_ServiceConnect.*\(HFPGW\|A2DP_SOURCE\)" "$t/calls")" = 2 ]'
    rm -f "$t/nbt-carplay-sound" "$t/nbt-aad-state"
    if [ $w = n ]; then check "CarPlay: refused, goes on" '[ $rc = 0 ] && [ ! -e "$t/nbtcp0" ] && grep -q "did not work, try 3" "$t/log"'
    else check "CarPlay link, way $w" '[ $rc = 0 ] && [ -e "$t/nbtcp0" ]'; fi
    [ $w = i ] && check "BMW's link closed once per call of the iPhone" 'grep -q "link: closed" "$t/log" && [ "$(grep -c "^BSS_GAP_ServiceDisconnect" "$t/calls")" = 2 ] && [ "$(grep -c "^BSS_USPP_Connect" "$t/calls")" = 2 ]'
    [ $w = p ] || check "CarPlay next to Android Auto's service: both announced ($w)" 'grep -q "ready: iAP2 service announced, CarPlay mark announced" "$t/log" && ! grep -q "name=.CarPlay.*type=DevB" "$t/calls"'
    check "CarPlay settings file ($w)" '[ "$mode" = 600 ] && [ ! -e "$t/nbt-aad-id4-cp.cfg" ] && printf "ssid=Direct-BMW 12345\nkey=abcdefgh12345678\nchannel=6\nbt=02:AB:CD:00:07:64\nname=BMW 12345\n" | cmp -s - "$t/cp"'
    check "CarPlay: the password is not in the log ($w)" '! grep -q abcdefgh "$t/log"'
done
rm -f "$t/nbt-aad-id4-ap.cfg" "$t/calls"*
"$t/app" --id4-bt probe > "$t/log" 2>&1
check "probe changes nothing" '! grep -q -E "_set|Register|Connect" "$t/calls"'
FAKE_WPA2=1 "$t/app" --id4-bt probe > "$t/log" 2>&1
check "probe hides the password" 'grep -q "keylist=(hidden)" "$t/log" && ! grep -q "car password" "$t/log"'

full 'stat -c %a "$t/nbt-aad-id4-ap.cfg" "$t/nbt-aad-id4-ap.bak" > "$t/mode"; key=$(sed -n "s/^Passphrase=//p" "$t/nbt-aad-id4-ap.cfg"); cp "$t/calls.state" "$t/during"'
check "ends cleanly" '[ $rc = 0 ] && same'
check "hotspot on while running" 'grep -q "dhcp=0 encryption=5 keylist={ .$key. } rf_on=1 ssid=.NBT-AA-" "$t/during"'
check "files are private" '[ "$(sort -u "$t/mode")" = 600 ]'
check "our password is not in the log" '[ ${#key} = 16 ] && ! grep -q "$key" "$t/log"'
check "only our service is accepted, at the first try" '[ "$(grep -c -E "^BSS_(USPP_Connect|GAP_ServiceConnect)" "$t/calls")" = 1 ] && grep "^BSS_USPP_Connect" "$t/calls" | grep -q "4DE17A00"'
check "and closed at the end" 'grep -q "^BSS_USPP_Disconnect handle=3" "$t/calls"'
FAKE_LATE=2 full
check "refused twice, then accepted" '[ $rc = 0 ] && same && [ "$(grep -c "^BSS_USPP_Connect" "$t/calls")" = 3 ] && grep -q "): BSS_USPP_OK" "$t/log"'
FAKE_LATE=3 FAKE_GAP=1 full
check "the long way after three refusals" '[ $rc = 0 ] && same && grep -q "(gap, .*): BSS_GAP_ERROR_NONE" "$t/log" && grep -q "^BSS_GAP_ServiceDisconnect" "$t/calls"'
NBT_ID4_ACCEPT=gap FAKE_GAP=1 full
check "only the long way on request" '[ $rc = 0 ] && same && ! grep -q "^BSS_USPP" "$t/calls"'
check "WPA2 and the password before the radio" '[ "$(grep -n "setKeylist" "$t/calls" | head -1 | cut -d: -f1)" -lt "$(grep -n "rf_on=1" "$t/calls" | head -1 | cut -d: -f1)" ]'
check "the radio off before the car's own settings" '[ "$(grep -n "rf_on=0" "$t/calls" | head -1 | cut -d: -f1)" -lt "$(grep -n "setEncryptionMode encryption=0" "$t/calls" | head -1 | cut -d: -f1)" ]'
check "nothing is saved to disk" '! grep -q "saveSettings" "$t/calls"'

NBT_ID4_CHANNEL=11 full 'cp "$t/calls.state" "$t/during"'
check "another channel, and back" '[ $rc = 0 ] && grep -q "channel=11" "$t/during" && same'
FAKE_WPA2=1 full
check "the car's own password is put back" '[ $rc = 0 ] && grep -q "broadcast_on=0 .*encryption=5 keylist={ .car password. } rf_on=0 ssid=.Marvell" "$t/calls.state" && ! grep -q "car password" "$t/log"'

rm -f "$t/calls"*; FAKE_RF=1 timeout 20 "$t/app" --id4-bt run > "$t/log" 2>&1; rc=$?
check "hotspot in use: nothing changed" '[ $rc = 1 ] && ! grep -q -E "_set|Spp" "$t/calls"'
for m in Encryption:NWS_IEEE80211_setEncryptionMode Keylist:NWS_IEEE80211_setKeylist SSID:NWS_IEEE80211_setSSID; do
    rm -f "$t/calls"* "$t"/nbt-aad-id4-ap.*
    FAKE_IGNORE=${m#*:} timeout 20 "$t/app" --id4-bt run > "$t/log" 2>&1
    check "${m%%:*} not taken: never on the air" '! grep -q "rf_on=1" "$t/calls"'
done

FAKE_DEAF=3 NBT_SPP_REREG_S=1 full
check "announced again until the phone asks" '[ $rc = 0 ] && same && [ "$(grep -c "^BSS_GAP_SppUuidRegister" "$t/calls")" -ge 3 ] && grep -q "accepting" "$t/log"'
FAKE_STALE=1 full
check "a service left from a killed run" '[ $rc = 0 ] && grep -q "accepting" "$t/log"'
FAKE_AGAIN=11000 full 'for i in $(seq 250); do [ "$(grep -c "): BSS_USPP_OK" "$t/log")" -ge 2 ] && break; sleep 0.1; done'
check "the link ends, the phone asks again: accepted again" '[ $rc = 0 ] && same && [ "$(grep -c "): BSS_USPP_OK" "$t/log")" -ge 2 ] && grep -q "never appeared; new in /dev since the start: none" "$t/log"'
rm -f "$t/calls"*; FAKE_SILENT=BSS_USPP_Connect "$t/app" --id4-bt run > "$t/log" 2>&1 & p=$!
for i in $(seq 50); do grep -q "^BSS_USPP_Connect" "$t/calls" 2>/dev/null && break; sleep 0.1; done
sleep 1; kill -TERM $p; s=$(date +%s); wait $p; rc=$?; s=$(( $(date +%s) - s ))
check "stopped while the car does not answer the accept: ends within 10 s, car as before" '[ $rc = 0 ] && [ $s -le 10 ] && same'
rm -f "$t/calls"*; FAKE_SILENT=BSS_USPP_Connect FAKE_GAP=1 "$t/app" --id4-bt run > "$t/log" 2>&1 & p=$!
for i in $(seq 600); do grep -q "): BSS_GAP_ERROR_NONE" "$t/log" && break; sleep 0.1; done
kill -TERM $p; wait $p; rc=$?
check "no answer to the accept: logged, and it goes on" '[ $rc = 0 ] && same && grep -q "(direct, .*): no reply" "$t/log" && grep -q "(gap, .*): BSS_GAP_ERROR_NONE" "$t/log"'

for m in NWS_IEEE80211_setSSID NWS_IEEE80211_setEncryptionMode NWS_IEEE80211_setKeylist NWS_IEEE80211_setRF NWS_DHCP_setMode BSS_GAP_RegisterEvents BSS_GAP_SppUuidRegister; do
    rm -f "$t/calls"* "$t"/nbt-aad-id4-ap.*
    FAKE_FAIL=$m timeout 20 "$t/app" --id4-bt run > "$t/log" 2>&1; rc=$?
    check "$m fails: ends by itself with an error" '[ $rc = 1 ]'
    check "$m fails: not offered to the phone" '[ ! -e "$t/nbt-aad-id4-ap.cfg" ]'
done
rm -f "$t/calls"* "$t"/nbt-aad-id4-ap.*
FAKE_FAIL=NWS_IEEE80211_getEncryptionMode timeout 20 "$t/app" --id4-bt run > "$t/log" 2>&1
check "unknown answers: nothing changed" '! grep -q -E "_set|SppUuid" "$t/calls"'

# killed, then restore
rm -f "$t/calls"* "$t"/nbt-aad-id4-ap.*; "$t/app" --id4-bt run > "$t/log" 2>&1 & p=$!
for i in $(seq 50); do grep -q accepting "$t/log" && break; sleep 0.1; done
kill -KILL $p; wait $p 2>/dev/null
check "the copy survives a kill" '[ -e "$t/nbt-aad-id4-ap.bak" ]'
rm -f "$t/calls"*; "$t/app" --id4-bt restore > "$t/log" 2>&1; rc=$?
check "restore" '[ $rc = 0 ] && [ ! -e "$t/nbt-aad-id4-ap.bak" ] && grep -q "setSSID ssid=.Marvell Micro AP" "$t/calls" && grep -q "rf_on=0" "$t/calls"'
[ $fails = 0 ] && echo "test_id4_bt_run: OK" || { echo "test_id4_bt_run: $fails FAILED"; tail -20 "$t/log"; exit 1; }
