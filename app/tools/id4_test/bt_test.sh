#!/bin/bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# One parked wireless test on an iDrive 4 unit from start to end, over the same shared SSH connection as car.sh.
#   SOCK=.. HOST=.. ./bt_test.sh run <nbt-aad> <log folder> [NBT_X=..]   copy, start, show how far the phone gets
#   SOCK=.. HOST=.. ./bt_test.sh watch <log folder>                      look again
#   SOCK=.. HOST=.. ./bt_test.sh end <log folder>                        stop, put everything back, check it, clean up
# WAIT: seconds to watch (120).
here=$(cd "$(dirname "$0")" && pwd)
c() { "$here/car.sh" "$@"; }
car() { timeout 60 ssh -S "$SOCK" -O proxy -o BatchMode=yes "$HOST" "$1" < /dev/null; }
alive() { car "echo up" 2>/dev/null | grep -q up || { echo "no connection to the car: log in first"; exit 3; }; }
fetch() { c btlog > "$1/bt.log" 2>/dev/null; c log "$1/aad.log" 2>/dev/null; }
# The steps in order; the last one seen is how far it got.
steps() {
    far=0; n=0
    while IFS='@' read -r file pat what; do
        n=$((n+1))
        if grep -q -E -- "$pat" "$1/$file" 2>/dev/null; then far=$n
            case "$shown" in *" $n "*) ;; *) echo "  ok  $n. $what"; shown="$shown $n " ;; esac
        fi
    done <<'S'
bt.log@\] ready:@hotspot on, Android Auto announced
bt.log@SERVICE_REQUEST service='AndroidAuto'@the phone asks for the Android Auto link
bt.log@\): BSS_(USPP_OK|GAP_ERROR_NONE);@we accepted it before the car could refuse
aad.log@opened /dev/nbtaa0@our program has the link
aad.log@handshake done@the phone has the hotspot's name and password
aad.log@AP client \(@the phone is on the hotspot
aad.log@Incoming Android Auto connection@the phone connects over WLAN
aad.log@TLS Handshake Complete@Android Auto session
aad.log@DcePlayer\] hardware decoder ready@video is being decoded
S
}
watch() {
    shown=; end=$(( $(date +%s) + ${WAIT:-120} ))
    while :; do
        fetch "$1"; steps "$1"
        [ $far -ge 9 ] && break
        [ "$(date +%s)" -ge $end ] && break
        sleep 3
    done
    [ $far -ge 9 ] && { sleep 15; fetch "$1"; }
    echo "got to step $far of 9"
    echo "--- answers to the phone:"; grep "accepting the phone" "$1/bt.log" | tail -8
    if [ $far -ge 3 ]; then echo "--- program:"; grep -E '^\[(Wireless|TcpServer|AASession|VideoManager|DcePlayer)' "$1/aad.log" | tail -25 | cut -c1-200; fi
}
case "$1" in
run)
    bin=${2:?the nbt-aad program}; out=${3:?log folder}; shift 3
    mkdir -p "$out"; alive
    c status 2>/dev/null | grep -q nbt-aad-id4 && { c stop || exit 1; }
    [ -s "$out/programs-before.txt" ] || car "on -f /net/hu-omap pidin ar" > "$out/programs-before.txt"
    car "ls -l /net/hu-omap/fs/sda0/opt/conn/data/hostapd.conf" > "$out/hostapd-before.txt"
    c put "$bin" || { echo "copying failed: not started"; exit 1; }
    c probe > "$out/probe-before.log" 2>&1 || { echo "the car did not answer the questions: not started"; tail -5 "$out/probe-before.log"; exit 1; }
    grep -q 'getRF.*rf_on=0' "$out/probe-before.log" || { echo "the hotspot is on or did not answer: not started"; grep getRF "$out/probe-before.log"; exit 1; }
    c start bt "$@" || exit 1
    watch "$out" ;;
watch) alive; watch "${2:?log folder}" ;;
end)
    out=${2:?log folder}; alive; bad=0
    fetch "$out"
    c stop || { echo "stop reported a problem: putting the hotspot back"; c restore || bad=1; }
    c probe > "$out/probe-after.log" 2>&1 || bad=1
    # Same settings as before? Without times and call numbers; who is connected over Bluetooth may have changed.
    f() { grep -E 'NWS_[A-Z0-9_]*get|LocalNameGet' "$1" | grep -v -E 'ClientList|Keylist' | sed 's/.*RESP [^ ]* //' | sort; }
    if [ -n "$(f "$out/probe-after.log")" ] && diff <(f "$out/probe-before.log") <(f "$out/probe-after.log"); then echo "hotspot settings: as before"
    else echo "WARNING: hotspot settings differ"; bad=1; fi
    car "ls -l /net/hu-omap/fs/sda0/opt/conn/data/hostapd.conf" | diff "$out/hostapd-before.txt" - && echo "hotspot file on disk: as before" || { echo "WARNING: the hotspot file on disk changed"; bad=1; }
    c clean || bad=1
    car "on -f /net/hu-omap pidin ar" > "$out/programs-after.txt"
    p() { sed -e 1d -e 's/^ *[0-9]* *//' "$1" | grep -v pidin | sort; }
    diff <(p "$out/programs-before.txt") <(p "$out/programs-after.txt") && echo "programs: as before" || echo "note: the program list differs, see above"
    [ $bad = 0 ] && echo "The car is as it was." || { echo "NOT everything is back, see above"; exit 1; } ;;
*) sed -n '4,9p' "$0"; exit 2 ;;
esac
