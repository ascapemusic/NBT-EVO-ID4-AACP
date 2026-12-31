#!/bin/bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# Host test: tools/id4_test/aa.sh start bt / stop with stand-in programs: Android Auto and CarPlay are switched on
# and off alone, share the hotspot and nbt-aad, and neither disturbs the other, also when one fails.
# Without PART: all three at the same time, each with a folder of its own. PART: both (the two entries), stick (over a USB Wi-Fi
# stick), start (with the car, failures, the restart guard) or watch (nbt-aad ends by itself or hangs, the hotspot's settings are not back).
me=$(realpath "$0"); cd "$(dirname "$0")/.." || exit 1
if [ $# = 0 ]; then
    l=$(mktemp -d); bad=0
    for p in both stick start watch; do bash "$me" $p > "$l/$p" 2>&1 & echo $! > "$l/$p.pid"; done
    for p in both stick start watch; do wait "$(cat "$l/$p.pid")" || bad=1; cat "$l/$p"; done
    rm -rf "$l"; [ $bad = 0 ] && echo "test_id4_aa_sh: OK"; exit $bad
fi
t=$(mktemp -d); trap 'pkill -f "$t/" 2>/dev/null; rm -rf "$t"' EXIT
mkdir "$t/ram" "$t/plug" "$t/bin"
sed -e "s#^D=/dev/shmem#D=$t/ram#" -e "s#^PATH=/bin#PATH=$t/bin:/bin#" -e "s#^LD_LIBRARY_PATH=.*#LD_LIBRARY_PATH=#" tools/id4_test/aa.sh > "$t/plug/aa.sh"
printf '#!/bin/sh\n[ "$1" = -p ] && tr "\\0" " " < /proc/$2/cmdline && echo\nexit 0\n' > "$t/bin/pidin"
cat > "$t/plug/nbt-aad-id4" <<X
#!/bin/bash
w=\${2:-main}; [ "\$1" = --id4-cluster ] && w=cluster
[ "\$1" = --idrive-places ] && { echo "iDrive: looked"; exit 0; }
if [ "\$1" = --keep-logs ]; then
    echo "\$2" > $t/logs-to; echo x >> $t/logs-n
    trap 'echo "stop logs" >> $t/logs-end; exit 0' TERM
    while :; do sleep 0.1; done
fi
[ \$w = restore ] && { echo "start restore" >> $t/order; [ -e $t/deaf ] && exit 1; rm -f $t/plug/ap.bak; exit 0; }
echo "start \$w carplay=\$NBT_CARPLAY" >> $t/order
echo "\$NBT_AA_SWITCH" > $t/switch-\$w
echo "\$NBT_KEY_MAP" > $t/keys-\$w
echo "\$NBT_DRIVER_SIDE \$NBT_VEHICLE \$NBT_VID_DPI" > $t/looks-\$w; echo "\$NBT_MINI" > $t/mini-\$w
echo "\$NBT_STEP_FILE" > $t/step-\$w
echo "\$NBT_WIRELESS \$NBT_USB \$NBT_AA_STICK \$NBT_AP_IP \$NBT_AA_PORT \${NBT_AP_CFG##*/} \$NBT_ID4_HOTSPOT \$NBT_ID4_CP_STICK" > $t/way-\$w
trap 'echo "stop \$w" >> $t/order; [ \$w = main ] && [ -e $t/ram/nbt-aad-id4.announced ] && touch $t/early; exit 0' TERM
[ \$w = run ] && echo "[Id4Bt] ready"
was=
while :; do
    sleep 0.1
    [ \$w = run ] || continue
    now=; [ -e $t/ram/nbt-aad-id4.announce ] && now=1
    [ "\$now" = "\$was" ] && continue
    was=\$now; sleep 0.7       # the car takes its time
    if [ -n "\$now" ]; then touch $t/ram/nbt-aad-id4.announced; echo "[Id4Bt] [  1.0] Android Auto switched on: announced"
    else rm -f $t/ram/nbt-aad-id4.announced; echo "[Id4Bt] [  2.0] Android Auto switched off: not announced any more"; fi
done
X
cat > "$t/plug/nbt-carplay" <<X
#!/bin/bash
echo "start nbt-carplay \$*" >> $t/order
echo "\$NBT_DRIVER_SIDE \$PWD" > $t/looks-cp; echo "\$NBT_CALLS" > $t/calls-cp; echo "\$NBT_MINI" > $t/mini-cp
[ "\$1" = --address-off ] && exit 0
[ -f $t/crash ] && exit 1
trap 'echo "stop nbt-carplay" >> $t/order; exit 0' TERM
while :; do sleep 0.1; done
X
cat > "$t/wifi-program" <<X
#!/bin/bash
echo "start nbt-wifi \$*" >> $t/order
trap 'echo "stop nbt-wifi" >> $t/order; exit 0' TERM
while :; do sleep 0.1; [ -e $t/wifi-ends ] && { rm $t/wifi-ends; echo "end nbt-wifi" >> $t/order; exit 1; }; done
X
chmod 755 "$t/bin/pidin" "$t/plug/"* "$t/wifi-program"
fails=0
check() { if eval "$2"; then :; else echo "FAIL: $1"; cat "$t/order" "$t/out"; fails=$((fails+1)); fi; }
aa() { sh "$t/plug/aa.sh" "$@" > "$t/out" 2>&1; rc=$?; }

phone() { printf '%-11.11s %10d 0 0 0 0 %s\n' "$1" 1 "$2" > "$t/ram/nbt-aad-state"; }   # nbt-aad's record
n() { grep -c "^$1\$" "$t/order"; }
up() { sh "$t/plug/aa.sh" status 2>/dev/null | grep -q -- "$1"; }
MAIN='nbt-aad-id4 $'; HOT='--id4-bt run'; CPB='--id4-bt carplay'; CP='/nbt-carplay'
announced() { [ -e "$t/ram/nbt-aad-id4.announce" ]; }

conn="$t/NbtCarPlay4/connection"

if [ $1 = both ]; then
# Android Auto alone
aa start bt
check "Android Auto alone" '[ $rc = 0 ] && up "$MAIN" && up "$HOT" && announced && ! up "$CP" && ! up "$CPB" && grep -q "^start main carplay=1" "$t/order"'
check "the TEL button is the phone app's" '[ "$(cat "$t/keys-main")" = 65540 ]'
check "nothing chosen on the Settings page" '[ "$(cat "$t/looks-main")" = "left bmw " ] && [ "$(cat "$t/mini-main")" = 0 ]'
LOGS='--keep-logs'
check "the logs are kept in the folder logs, by one program" 'up "$LOGS" && [ "$(cat "$t/logs-to")" = "$t/plug/logs" ] && [ $(wc -l < "$t/logs-n") = 1 ]'
aa idrive-places; check "the search for the buttons' places, nothing else touched" '[ $rc = 0 ] && [ "$(cat "$t/out")" = "iDrive: looked" ] && up "$MAIN" && [ $(n "stop.*") = 0 ]'
aa start bt; check "twice: refused" '[ $rc = 1 ] && grep -q "already running" "$t/out"'
# CarPlay comes and goes next to it: nothing of Android Auto is touched
phone connected aa
aa cp-start
check "CarPlay added" '[ $rc = 0 ] && up "$CP" && up "$CPB" && [ $(n "stop.*") = 0 ] && grep -q -- "start nbt-carplay --cfg $t/ram/nbt-aad-id4-cp.cfg --state $t/plug/carplay-state --nav $t/ram/nbt-carplay-nav.state --sound\$" "$t/order"'
echo secret > "$t/ram/nbt-aad-id4-cp.cfg"
aa cp-stop
check "CarPlay away, Android Auto untouched" '[ $rc = 0 ] && ! up "$CP" && ! up "$CPB" && up "$MAIN" && up "$HOT" && announced && [ $(n "stop main") = 0 ] && [ $(n "stop run") = 0 ] && [ ! -e "$t/ram/nbt-aad-id4-cp.cfg" ]'
aa cp-start; phone idle -; rm "$t/order"
# Android Auto off while CarPlay is on: the hotspot stays, the service goes
aa stop
check "Android Auto off, CarPlay goes on" '[ $rc = 0 ] && up "$CP" && up "$MAIN" && up "$HOT" && ! announced && [ ! -e "$t/order" ]'
aa start bt; check "and on again without a restart" '[ $rc = 0 ] && announced && [ ! -e "$t/order" ]'
touch "$t/order"; phone connected aa
sleep 1.5; rm -f "$t/early"
aa stop; check "the service is gone before the phone is let go" '[ ! -e "$t/early" ] && [ "$(cat "$t/switch-main")" = "$t/ram/nbt-aad-id4.aa-on" ]'
check "off with its phone connected: nbt-aad started afresh, hotspot and CarPlay stay" '[ $rc = 0 ] && [ $(n "stop main") = 1 ] && up "$MAIN" && [ $(n "stop run") = 0 ] && up "$CP" && ! announced'
phone idle -; rm -f "$t/ram/nbt-aad-id4.announced"
echo right > "$t/plug/driver.right"; echo mini > "$t/plug/car.brand"; echo large > "$t/plug/picture.size"; echo on > "$t/plug/mini-screen.on"
aa restart; check "Android Auto's Restart leaves CarPlay" '[ $rc = 0 ] && up "$CP" && announced && [ $(n "stop nbt-carplay") = 0 ] && [ $(n "stop run") = 0 ]'
check "the Settings page's choices, after Restart" '[ "$(cat "$t/looks-main")" = "right mini 150" ] && [ "$(cat "$t/mini-main")" = 1 ]'
echo rr > "$t/plug/car.brand"; echo NBT_VID_DPI=145 > "$t/plug/settings"
check "the calls in the car are off by default" '[ "$(cat "$t/calls-cp")" = 0 ]'; touch "$t/plug/carplay-calls.on"
aa cp-restart; check "the calls in the car, after CarPlay's Restart" '[ "$(cat "$t/calls-cp")" = 1 ]'; rm "$t/plug/carplay-calls.on"
check "the MINI's screen, for CarPlay too" '[ "$(cat "$t/mini-cp")" = 1 ]'; rm "$t/plug/mini-screen.on"
check "CarPlay's Restart leaves Android Auto" '[ $rc = 0 ] && up "$CP" && announced && [ $(n "stop nbt-carplay") = 1 ] && [ $(n "stop main") = 2 ]'
check "CarPlay: the driver's side, and the folder with car.brand" '[ "$(cat "$t/looks-cp")" = "right $t/plug" ]'
rm "$t/plug/driver.right" "$t/plug/car.brand" "$t/plug/settings"
for x in "smallest 110" "small 120" "medium 130"; do
    echo ${x% *} > "$t/plug/picture.size"; aa restart; check "picture size ${x% *}" '[ $rc = 0 ] && [ "$(cat "$t/looks-main")" = "left bmw ${x#* }" ]'
done
check "the status line's file" '[ "$(cat "$t/step-main")" = "$t/ram/nbt-aad-step" ]'
rm "$t/plug/picture.size"
aa stop; rm "$t/order"; aa cp-stop
check "the last one off: all ends, CarPlay before the hotspot" '[ $rc = 0 ] && [ $(n "stop.*") = 5 ] && [ "$(grep -n "^stop carplay" "$t/order" | cut -d: -f1)" -lt "$(grep -n "^stop run" "$t/order" | cut -d: -f1)" ] && ! up "$MAIN" && ! up "$HOT"'
check "the logs are kept until then, still by the same program" '! up "$LOGS" && [ $(wc -l < "$t/logs-end") = 1 ] && [ $(wc -l < "$t/logs-n") = 1 ]'
touch "$t/plug/logs.off"; aa start bt; check "logs.off" 'up "$MAIN" && ! up "$LOGS"'; aa stop; rm "$t/plug/logs.off"; touch "$t/order"
# CarPlay alone
rm "$t/order"; aa cp-start
check "CarPlay alone: hotspot on, Android Auto not announced" '[ $rc = 0 ] && up "$CP" && up "$HOT" && up "$MAIN" && ! announced'
# wired Android Auto next to it
echo wired > "$t/plug/connection"; aa start bt
check "wired Android Auto added: hotspot stays for CarPlay" '[ $rc = 0 ] && [ "$(cat "$t/ram/nbt-aad-id4.mode")" = usb ] && up "$HOT" && up "$CP" && ! announced && [ $(n "stop run") = 0 ]'
aa cp-stop; check "CarPlay off: no hotspot for wired Android Auto" '[ $rc = 0 ] && up "$MAIN" && ! up "$HOT" && ! up "$CP"'
# CarPlay by cable: one program, no Bluetooth part, and a hotspot only if Android Auto needs it
mkdir "$t/NbtCarPlay4"; echo wired > "$conn"; SND="--id4-bt sound"; touch "$t/NbtCarPlay4/sound-bluetooth"
rm "$t/order"; aa cp-start
check "both by cable: no hotspot at all" '[ $rc = 0 ] && grep -q "by cable" "$t/out" && up "$CP --usb" && up "$MAIN" && ! up "$CPB" && ! up "$HOT" && ! announced && grep -q -- "^start nbt-carplay --usb --state $t/plug/carplay-state --nav $t/ram/nbt-carplay-nav.state\$" "$t/order" && [ $(n "st.* main.*") = 0 ]'
aa cp-start; check "by cable, twice: refused" '[ $rc = 1 ] && grep -q "already running" "$t/out"'
aa stop; rm "$t/plug/connection"
check "wired Android Auto off: CarPlay by cable goes on" '[ $rc = 0 ] && up "$CP --usb" && up "$MAIN" && ! up "$HOT"'
aa cp-stop; check "the last one, by cable, off" '[ $rc = 0 ] && ! up "$CP" && ! up "$MAIN" && [ $(n "stop nbt-carplay") = 1 ]'
rm "$t/NbtCarPlay4/sound-bluetooth" "$t/order"; aa cp-start
check "by cable with CarPlay's own sound: the helper that closes the car's links" '[ $rc = 0 ] && grep -q -- "^start nbt-carplay --usb .*nav.state --sound\$" "$t/order" && up "$SND" && ! up "$CPB" && ! up "$HOT"'
aa cplog; check "its log is shown too" '[ $rc = 0 ]'
aa cp-stop; check "both end" '[ $rc = 0 ] && ! up "$CP" && ! up "$SND" && [ $(n "stop sound") = 1 ] && [ "$(grep -n "^stop nbt-carplay" "$t/order" | cut -d: -f1)" -lt "$(grep -n "^stop sound" "$t/order" | cut -d: -f1)" ]'
touch "$t/NbtCarPlay4/sound-bluetooth"
rm "$t/order"; aa cp-start; check "CarPlay by cable alone: no hotspot" '[ $rc = 0 ] && up "$CP --usb" && up "$MAIN" && ! up "$HOT" && ! announced'
aa start bt; check "wireless Android Auto next to it: the hotspot comes, CarPlay is left alone" '[ $rc = 0 ] && up "$HOT" && announced && up "$CP --usb" && ! up "$CPB" && [ $(n "stop.*") = 0 ]'
touch "$t/ram/nbt-carplay-trust"; rm "$conn"; touch "$t/ram/nbt-carplay-address"; aa cp-stop; aa cp-start
check "a killed run's second address is taken away" '[ "$(n "start nbt-carplay --address-off")" = 1 ] && [ ! -e "$t/ram/nbt-carplay-address" ]'
check "sound over Bluetooth" 'grep -q -- "^start nbt-carplay --cfg .*nav.state\$" "$t/order"'; rm "$t/NbtCarPlay4/sound-bluetooth"
check "back to wireless: its Bluetooth part, nothing of the cable left" '[ $rc = 0 ] && up "$CP --cfg" && up "$CPB" && ! up "$CP --usb" && [ ! -e "$t/ram/nbt-carplay-trust" ] && [ $(n "stop run") = 0 ]'
echo wired > "$conn"; aa start bt; check "the row changed: nothing happens before CarPlay's Restart" 'up "$CP --cfg" && up "$CPB"'
aa cp-restart; check "Restart: now by cable, the hotspot stays for Android Auto" '[ $rc = 0 ] && up "$CP --usb" && ! up "$CPB" && up "$HOT" && up "$MAIN" && [ $(n "stop main") = 0 ]'
aa stop; check "Android Auto off: no hotspot for CarPlay by cable" '[ $rc = 0 ] && ! up "$HOT" && up "$CP --usb"'
touch "$t/crash"; aa cp-restart; check "by cable it ends at once: all off" '[ $rc = 1 ] && ! up "$CP" && ! up "$MAIN"'; rm "$t/crash"
aa stop-all
fi
if [ $1 = stick ]; then
mkdir "$t/NbtCarPlay4"
# over a USB Wi-Fi stick: nbt-wifi runs while an entry needs it, and the hotspot only for one that needs that
WIFI='/nbt-wifi --dir'; way() { cat "$t/way-$1"; }; sconn="$t/plug/connection"
rm -f "$t/order"; touch "$t/order"; echo stick > "$sconn"; aa start bt
check "stick without its program: says so, nothing is left running" '[ $rc = 1 ] && grep -q "nbt-wifi is not in" "$t/out" && ! up "$MAIN" && ! up "$HOT"'
cp "$t/wifi-program" "$t/plug/nbt-wifi"; rm -f "$t/order"; aa start bt
check "Android Auto over the stick" '[ $rc = 0 ] && up "$WIFI $t/plug" && up "$HOT" && up "$MAIN" && [ "$(cat "$t/ram/nbt-aad-id4.announce")" = stick ] && [ "$(cat "$t/ram/nbt-aad-id4.mode")" = stick ]'
check "nbt-aad and the helper know it" '[ "$(way main)" = "1 0 1 192.168.105.1 8100 nbt-aad-id4-stick.cfg 0 " ] && [ "$(way run | cut -d" " -f7)" = 0 ]'
check "nbt-wifi first" '[ "$(grep -n "^start nbt-wifi" "$t/order" | cut -d: -f1)" -lt "$(grep -n "^start run" "$t/order" | cut -d: -f1)" ]'
echo stick > "$conn"; aa cp-start
check "CarPlay over the stick too: nothing starts again" '[ $rc = 0 ] && up "$CP --stick --cfg" && up "$CPB" && [ "$(way carplay | cut -d" " -f8)" = 1 ] && [ $(n "stop.*") = 0 ] && [ $(n "start nbt-wifi.*") = 1 ] && [ $(n "start run.*") = 1 ]'
touch "$t/wifi-ends"; sleep 5
check "nbt-wifi ended by itself: started again" '[ $(n "end nbt-wifi") = 1 ] && [ $(n "start nbt-wifi.*") = 2 ] && up "$WIFI"'
aa wifilog; check "its log" '[ $rc = 0 ]'
aa stop; check "Android Auto off: CarPlay and the stick go on" '[ $rc = 0 ] && up "$CP --stick" && up "$WIFI" && ! up "$HOT" && ! announced && [ $(n "stop nbt-wifi") = 0 ] && [ $(n "stop main") = 0 ]'
rm "$sconn"; aa start bt
check "Android Auto over the hotspot next to it" '[ $rc = 0 ] && up "$HOT" && [ "$(way run | cut -d" " -f7)" = 1 ] && [ "$(cat "$t/ram/nbt-aad-id4.announce")" = on ] && up "$CP --stick" && up "$WIFI" && [ $(n "stop nbt-carplay") = 0 ]'
rm "$t/order"; echo stick > "$sconn"; aa restart
check "back to the stick: the helper again, now without the hotspot" '[ $rc = 0 ] && [ $(n "stop run") = 1 ] && [ $(n "start run.*") = 1 ] && [ "$(way run | cut -d" " -f7)" = 0 ] && up "$CP --stick" && [ $(n "stop nbt-wifi") = 0 ]'
rm "$conn"; rm "$t/order"; aa cp-restart
check "CarPlay over the hotspot next to it" '[ $rc = 0 ] && up "$CP --cfg" && [ "$(way run | cut -d" " -f7)" = 1 ] && up "$WIFI" && [ "$(way carplay | cut -d" " -f8)" = 0 ] && [ "$(cat "$t/ram/nbt-aad-id4.announce")" = stick ]'
aa stop; check "the last one on the stick off: nbt-wifi ends" '[ $rc = 0 ] && ! up "$WIFI" && [ $(n "stop nbt-wifi") = 1 ] && up "$CP --cfg" && up "$HOT"'
sleep 4; check "and stays off" '! up "$WIFI" && [ $(n "start nbt-wifi.*") = 0 ]'
echo wired > "$conn"; aa cp-restart; aa start bt
check "one by cable, one over the stick: no hotspot" '[ $rc = 0 ] && up "$CP --usb" && up "$WIFI" && [ "$(way run | cut -d" " -f7)" = 0 ]'
aa clean; check "clean refuses while it runs" '[ $rc = 1 ]'
aa stop-all; check "all off, nbt-wifi before the helper" '[ $rc = 0 ] && ! up "$WIFI" && ! up "$HOT" && ! up "$MAIN" && [ ! -e "$t/ram/nbt-aad-id4.wifi-on" ] && [ "$(grep -n "^stop nbt-wifi" "$t/order" | tail -1 | cut -d: -f1)" -lt "$(grep -n "^stop run" "$t/order" | tail -1 | cut -d: -f1)" ]'
aa start stick; check "start stick, by name" '[ $rc = 0 ] && up "$WIFI" && up "$MAIN"'; aa stop
fi
if [ $1 = start ]; then
# both start with the car at the same moment
touch "$t/order"; rm "$t/order"; sh "$t/plug/aa.sh" later 1 > "$t/o1" 2>&1 & a=$!; sh "$t/plug/aa.sh" cp-later 1 > "$t/o2" 2>&1 & b=$!
wait $a; ra=$?; wait $b; rb=$?
check "both start with the car: one of each" '[ $ra = 0 ] && [ $rb = 0 ] && up "$CP" && announced && [ $(n "start run.*") = 1 ] && [ $(n "start main.*") = 1 ] && [ $(n "start nbt-carplay.*") = 1 ] && [ ! -e "$t/ram/nbt-aad-id4.lock" ]'
aa stop-all; check "everything off" '[ $rc = 0 ] && ! up "$MAIN" && ! up "$HOT" && ! up "$CP"'
# a lock left behind by a killed aa.sh
echo 999999 > "$t/ram/nbt-aad-id4.lock"; aa start bt; check "stale lock" '[ $rc = 0 ] && up "$MAIN"'; aa stop
# many waiters on a slow unit (Restart pressed again and again): one at a time, and nobody goes on without the lock
mkdir "$t/many"; printf '#!/bin/sh\nsleep 0.4\n%s\n' "$(sed 1d "$t/bin/pidin")" > "$t/many/pidin"; chmod 755 "$t/many/pidin"
{ echo 'LOCK=$1/aa.sh-lock'; sed -n '/^lock() {/,/^}/p' tools/id4_test/aa.sh; echo 'lock; mkdir $1/in || echo "two at once"; sleep 0.7; rmdir $1/in'; } > "$t/many/aa.sh"
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do PATH="$t/many:$PATH" sh "$t/many/aa.sh" "$t/many" >> "$t/many/out" 2>&1 & w="$w $!"; done; wait $w
cp "$t/many/out" "$t/out"; check "12 at the lock: one at a time" '[ ! -s "$t/many/out" ] && [ ! -e "$t/many/aa.sh-lock" ]'
# failures stay on their own side
touch "$t/crash"; rm "$t/order"; aa start bt; aa cp-start
check "CarPlay ends at once: Android Auto runs" '[ $rc = 1 ] && grep -q "Android Auto is not affected" "$t/out" && up "$MAIN" && up "$HOT" && announced && ! up "$CPB" && [ ! -e "$t/ram/nbt-aad-id4.cp-on" ]'
aa stop; aa cp-start; check "alone: nothing is left running" '[ $rc = 1 ] && ! up "$MAIN" && ! up "$HOT"'
rm "$t/crash" "$t/plug/nbt-carplay"; rm "$t/order"
aa cp-start; check "not installed" '[ $rc = 1 ] && [ ! -e "$t/order" ]'
aa start bt; check "without nbt-carplay: Android Auto as before" '[ $rc = 0 ] && grep -q "^start main carplay=$" "$t/order"'
aa stop; aa clean
# the restart guard: counts only with a phone, forgotten when the unit goes on, left out after 3, back at the driver's word
boot() { aa stop-all; rm -f "$t/ram/nbt-aad-id4.guard"; }; G="$t/plug/start.guard"; export NBT_GUARD_S=4
boot; phone idle -; aa later 0; sleep 4
check "guard: no phone, not counted" '[ $rc = 0 ] && up "$MAIN" && [ ! -e "$G" ]'
phone connected aa; sleep 3.5; check "guard: counted once a phone is there" '[ "$(cat "$G")" = 1 ]'
sleep 4.5; check "guard: forgotten when the unit goes on" '[ "$(cat "$G")" = 0 ]'
echo 3 > "$G"; boot; aa later 0
check "guard: left out after 3" '[ $rc = 0 ] && ! up "$MAIN" && grep -q "restart guard: 3 quick" "$t/out" && [ "$(cat "$G")" = 0 ]'
aa cp-later 0; check "guard: the other entry too" '[ $rc = 0 ] && ! up "$MAIN"'
aa start bt; check "guard: Open starts it" '[ $rc = 0 ] && up "$MAIN" && [ "$(cat "$t/ram/nbt-aad-id4.guard")" = lifted ]'
boot; aa later 0; check "guard: the next start of the unit tries again" '[ $rc = 0 ] && up "$MAIN"'
touch "$G.off"; echo 3 > "$G"; boot; aa later 0; check "guard: switched off" '[ $rc = 0 ] && up "$MAIN"'
phone idle -; rm -f "$G" "$G.off"; pkill -f "aa.sh later" ; boot; aa start bt
aa clean; check "clean refuses while it runs" '[ $rc = 1 ]'; aa stop; aa clean; rm -f "$t/ram/nbt-aad-id4.announced"
check "clean" '[ $rc = 0 ] && [ -z "$(ls "$t/ram")" ]'
fi
if [ $1 = watch ]; then
export NBT_WATCH_S=0.3; L="$t/ram/nbt-aad-id4-watch.log"
main() { cat "$t/ram/nbt-aad-id4.pid"; }; starts() { for i in $(seq 100); do [ $(n "start main.*") -ge $1 ] && break; sleep 0.1; done; sleep 4; }
beat() { printf 'idle        %10d 0 %05d 0 0 -\n' "$(main)" "$1" > "$t/ram/nbt-aad-state"; }
touch "$t/order"; rm "$t/order"; aa start bt; a=$(main); sleep 1; check "runs: left alone" '[ $(n "start main.*") = 1 ] && [ ! -e "$L" ]'
kill -KILL $a; starts 2
check "ended by itself: started again, the hotspot stays" '[ $(n "start main.*") = 2 ] && up "$MAIN" && [ "$(main)" != $a ] && [ $(n "stop run") = 0 ] && grep -q "started again, 1 of 3" "$L"'
kill -KILL $(main); starts 3; kill -KILL $(main); starts 4; check "3 times" '[ $(n "start main.*") = 4 ] && up "$MAIN"'
kill -KILL $(main); sleep 5; check "then no more" '[ $(n "start main.*") = 4 ] && ! up "$MAIN" && grep -q "left alone now" "$L"'
aa stop-all; rm "$t/order"; aa start bt; kill -KILL $(main); starts 2; check "started by hand: looked after again" '[ $(n "start main.*") = 2 ] && up "$MAIN"'
aa stop-all; sleep 1; check "stopped on purpose: stays off" '[ $rc = 0 ] && ! up "$MAIN" && [ $(n "start main.*") = 2 ] && [ ! -e "$t/ram/nbt-aad-id4.watch" ]'
rm "$t/order" "$L"; aa start bt; a=$(main); for i in $(seq 1 30); do beat $i; sleep 0.1; done
check "its beat goes on: left alone" '[ "$(main)" = $a ] && [ $(n "start main.*") = 1 ] && [ ! -e "$L" ]'
starts 2; check "its beat stands still: ended and started again" '[ "$(main)" != $a ] && up "$MAIN" && grep -q "(pid $a) hangs" "$L" && [ $(n "start main.*") = 2 ]'
printf 'idle        %10d 0 0 0 0 -\n' "$(main)" > "$t/ram/nbt-aad-state"; sleep 3; check "one that does not count: left alone" '[ $(n "start main.*") = 2 ]'
aa stop-all
# a power cut left the car's own hotspot settings behind: put back first; the cable does not have to wait for that
rm "$t/order"; touch "$t/plug/ap.bak"; aa start usb
check "the settings are put back before a start by cable" '[ $rc = 0 ] && [ $(n "start restore.*") = 1 ] && [ ! -e "$t/plug/ap.bak" ] && up "$MAIN"'
aa stop-all; touch "$t/plug/ap.bak" "$t/deaf"; aa start usb
check "the car does not take them: by cable it runs, with a warning" '[ $rc = 0 ] && grep -q "WARNING: the hotspot settings" "$t/out" && up "$MAIN" && [ -e "$t/plug/ap.bak" ]'
rm "$t/deaf"; aa stop-all; check "off: tried again" '[ $rc = 0 ] && [ ! -e "$t/plug/ap.bak" ] && ! up "$MAIN"'
fi
[ $fails = 0 ] && echo "$1: OK" || { echo "test_id4_aa_sh, $1: $fails FAILED"; exit 1; }
