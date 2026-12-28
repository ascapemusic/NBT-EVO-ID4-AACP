#!/bin/bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# Host test: tools/id4_test/aa.sh start bt / stop with stand-in programs: Android Auto and CarPlay are switched on
# and off alone, share the hotspot and nbt-aad, and neither disturbs the other, also when one fails.
cd "$(dirname "$0")/.." || exit 1
t=$(mktemp -d); trap 'pkill -f "$t/" 2>/dev/null; rm -rf "$t"' EXIT
mkdir "$t/ram" "$t/plug" "$t/bin"
sed -e "s#^D=/dev/shmem#D=$t/ram#" -e "s#^PATH=/bin#PATH=$t/bin:/bin#" -e "s#^LD_LIBRARY_PATH=.*#LD_LIBRARY_PATH=#" tools/id4_test/aa.sh > "$t/plug/aa.sh"
printf '#!/bin/sh\n[ "$1" = -p ] && tr "\\0" " " < /proc/$2/cmdline && echo\nexit 0\n' > "$t/bin/pidin"
cat > "$t/plug/nbt-aad-id4" <<X
#!/bin/bash
w=\${2:-main}; [ "\$1" = --id4-cluster ] && w=cluster
echo "start \$w carplay=\$NBT_CARPLAY" >> $t/order
echo "\$NBT_AA_SWITCH" > $t/switch-\$w
echo "\$NBT_KEYS_IDRIVE \$NBT_KEY_MAP" > $t/keys-\$w
echo "\$NBT_DRIVER_SIDE \$NBT_VEHICLE \$NBT_VID_DPI" > $t/looks-\$w
echo "\$NBT_STEP_FILE" > $t/step-\$w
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
echo "\$NBT_DRIVER_SIDE \$PWD" > $t/looks-cp
[ "\$1" = --address-off ] && exit 0
[ -f $t/crash ] && exit 1
trap 'echo "stop nbt-carplay" >> $t/order; exit 0' TERM
while :; do sleep 0.1; done
X
chmod 755 "$t/bin/pidin" "$t/plug/"*
fails=0
check() { if eval "$2"; then :; else echo "FAIL: $1"; cat "$t/order" "$t/out"; fails=$((fails+1)); fi; }
aa() { sh "$t/plug/aa.sh" "$@" > "$t/out" 2>&1; rc=$?; }

phone() { printf '%-11.11s %10d 0 0 0 0 %s\n' "$1" 1 "$2" > "$t/ram/nbt-aad-state"; }   # nbt-aad's record
n() { grep -c "^$1\$" "$t/order"; }
up() { sh "$t/plug/aa.sh" status 2>/dev/null | grep -q -- "$1"; }
MAIN='nbt-aad-id4 $'; HOT='--id4-bt run'; CPB='--id4-bt carplay'; CP='/nbt-carplay'
announced() { [ -e "$t/ram/nbt-aad-id4.announce" ]; }

# Android Auto alone
aa start bt
check "Android Auto alone" '[ $rc = 0 ] && up "$MAIN" && up "$HOT" && announced && ! up "$CP" && ! up "$CPB" && grep -q "^start main carplay=1" "$t/order"'
check "the TEL button is the phone app's" '[ "$(cat "$t/keys-main")" = "1 65540" ]'
check "nothing chosen on the Settings page" '[ "$(cat "$t/looks-main")" = "left bmw " ]'
aa start bt; check "twice: refused" '[ $rc = 1 ] && grep -q "already running" "$t/out"'
# CarPlay comes and goes next to it: nothing of Android Auto is touched
phone connected aa
aa cp-start
check "CarPlay added" '[ $rc = 0 ] && up "$CP" && up "$CPB" && [ $(n "stop.*") = 0 ] && grep -q -- "start nbt-carplay --cfg $t/ram/nbt-aad-id4-cp.cfg --state $t/plug/carplay-state --nav $t/ram/nbt-aad-nav.state --sound\$" "$t/order"'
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
echo right > "$t/plug/driver.right"; echo mini > "$t/plug/car.brand"; echo large > "$t/plug/picture.size"
aa restart; check "Android Auto's Restart leaves CarPlay" '[ $rc = 0 ] && up "$CP" && announced && [ $(n "stop nbt-carplay") = 0 ] && [ $(n "stop run") = 0 ]'
check "the Settings page's choices, after Restart" '[ "$(cat "$t/looks-main")" = "right mini 150" ]'
echo rr > "$t/plug/car.brand"; echo NBT_VID_DPI=145 > "$t/plug/settings"
aa cp-restart; check "CarPlay's Restart leaves Android Auto" '[ $rc = 0 ] && up "$CP" && announced && [ $(n "stop nbt-carplay") = 1 ] && [ $(n "stop main") = 2 ]'
check "CarPlay: the driver's side, and the folder with car.brand" '[ "$(cat "$t/looks-cp")" = "right $t/plug" ]'
rm "$t/plug/driver.right" "$t/plug/car.brand" "$t/plug/settings"
for x in "smallest 110" "small 120" "medium 130"; do
    echo ${x% *} > "$t/plug/picture.size"; aa restart; check "picture size ${x% *}" '[ $rc = 0 ] && [ "$(cat "$t/looks-main")" = "left bmw ${x#* }" ]'
done
check "the status line's file" '[ "$(cat "$t/step-main")" = "$t/ram/nbt-aad-step" ]'
rm "$t/plug/picture.size"
aa stop; rm "$t/order"; aa cp-stop
check "the last one off: all ends, CarPlay before the hotspot" '[ $rc = 0 ] && [ $(n "stop.*") = 5 ] && [ "$(grep -n "^stop carplay" "$t/order" | cut -d: -f1)" -lt "$(grep -n "^stop run" "$t/order" | cut -d: -f1)" ] && ! up "$MAIN" && ! up "$HOT"'
# CarPlay alone
rm "$t/order"; aa cp-start
check "CarPlay alone: hotspot on, Android Auto not announced" '[ $rc = 0 ] && up "$CP" && up "$HOT" && up "$MAIN" && ! announced'
# wired Android Auto next to it
echo wired > "$t/plug/connection"; aa start bt
check "wired Android Auto added: hotspot stays for CarPlay" '[ $rc = 0 ] && [ "$(cat "$t/ram/nbt-aad-id4.mode")" = usb ] && up "$HOT" && up "$CP" && ! announced && [ $(n "stop run") = 0 ]'
aa cp-stop; check "CarPlay off: no hotspot for wired Android Auto" '[ $rc = 0 ] && up "$MAIN" && ! up "$HOT" && ! up "$CP"'
# CarPlay by cable: one program, no Bluetooth part, and a hotspot only if Android Auto needs it
conn="$t/NbtCarPlay4/connection"; mkdir "$t/NbtCarPlay4"; echo wired > "$conn"
rm "$t/order"; aa cp-start
check "both by cable: no hotspot at all" '[ $rc = 0 ] && grep -q "by cable" "$t/out" && up "$CP --usb" && up "$MAIN" && ! up "$CPB" && ! up "$HOT" && ! announced && grep -q -- "^start nbt-carplay --usb --state $t/plug/carplay-state --nav $t/ram/nbt-aad-nav.state\$" "$t/order" && [ $(n "st.* main.*") = 0 ]'
aa cp-start; check "by cable, twice: refused" '[ $rc = 1 ] && grep -q "already running" "$t/out"'
aa stop; rm "$t/plug/connection"
check "wired Android Auto off: CarPlay by cable goes on" '[ $rc = 0 ] && up "$CP --usb" && up "$MAIN" && ! up "$HOT"'
aa cp-stop; check "the last one, by cable, off" '[ $rc = 0 ] && ! up "$CP" && ! up "$MAIN" && [ $(n "stop nbt-carplay") = 1 ]'
rm "$t/order"; aa cp-start; check "CarPlay by cable alone: no hotspot" '[ $rc = 0 ] && up "$CP --usb" && up "$MAIN" && ! up "$HOT" && ! announced'
aa start bt; check "wireless Android Auto next to it: the hotspot comes, CarPlay is left alone" '[ $rc = 0 ] && up "$HOT" && announced && up "$CP --usb" && ! up "$CPB" && [ $(n "stop.*") = 0 ]'
touch "$t/ram/nbt-carplay-trust"; rm "$conn"; touch "$t/NbtCarPlay4/sound-bluetooth" "$t/ram/nbt-carplay-address"; aa cp-stop; aa cp-start
check "a killed run's second address is taken away" '[ "$(n "start nbt-carplay --address-off")" = 1 ] && [ ! -e "$t/ram/nbt-carplay-address" ]'
check "sound over Bluetooth" 'grep -q -- "^start nbt-carplay --cfg .*nav.state\$" "$t/order"'; rm "$t/NbtCarPlay4/sound-bluetooth"
check "back to wireless: its Bluetooth part, nothing of the cable left" '[ $rc = 0 ] && up "$CP --cfg" && up "$CPB" && ! up "$CP --usb" && [ ! -e "$t/ram/nbt-carplay-trust" ] && [ $(n "stop run") = 0 ]'
echo wired > "$conn"; aa start bt; check "the row changed: nothing happens before CarPlay's Restart" 'up "$CP --cfg" && up "$CPB"'
aa cp-restart; check "Restart: now by cable, the hotspot stays for Android Auto" '[ $rc = 0 ] && up "$CP --usb" && ! up "$CPB" && up "$HOT" && up "$MAIN" && [ $(n "stop main") = 0 ]'
aa stop; check "Android Auto off: no hotspot for CarPlay by cable" '[ $rc = 0 ] && ! up "$HOT" && up "$CP --usb"'
touch "$t/crash"; aa cp-restart; check "by cable it ends at once: all off" '[ $rc = 1 ] && ! up "$CP" && ! up "$MAIN"'; rm "$t/crash"
aa stop-all; rm -r "$t/NbtCarPlay4"
# both start with the car at the same moment
rm "$t/order"; sh "$t/plug/aa.sh" later 1 > "$t/o1" 2>&1 & a=$!; sh "$t/plug/aa.sh" cp-later 1 > "$t/o2" 2>&1 & b=$!
wait $a; ra=$?; wait $b; rb=$?
check "both start with the car: one of each" '[ $ra = 0 ] && [ $rb = 0 ] && up "$CP" && announced && [ $(n "start run.*") = 1 ] && [ $(n "start main.*") = 1 ] && [ $(n "start nbt-carplay.*") = 1 ] && [ ! -e "$t/ram/nbt-aad-id4.lock" ]'
aa stop-all; check "everything off" '[ $rc = 0 ] && ! up "$MAIN" && ! up "$HOT" && ! up "$CP"'
# a lock left behind by a killed aa.sh
echo 999999 > "$t/ram/nbt-aad-id4.lock"; aa start bt; check "stale lock" '[ $rc = 0 ] && up "$MAIN"'; aa stop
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
[ $fails = 0 ] && echo "test_id4_aa_sh: OK" || { echo "test_id4_aa_sh: $fails FAILED"; exit 1; }
