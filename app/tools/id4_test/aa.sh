#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# Runs on an iDrive 4 unit, on hu-omap, from /dev/shmem (RAM): a restart of the unit removes everything.
#   aa.sh start usb|wlan|bt [NBT_NAME=value ...]     aa.sh probe | stop | restore | btlog | status | clean
#   aa.sh restart | later <seconds> | reboot         (the iDrive menu page: Restart, "Start with the car", Reboot)
#   aa.sh cp-start | cp-stop | cp-restart | cp-later <seconds> | cplog      (the CarPlay menu entry)   aa.sh stop-all
# Android Auto and CarPlay are two separate menu entries, each switched on and off alone. They share what the car has only
# once: the hotspot (--id4-bt run) and the program that shows the picture (nbt-aad). These run while either is on (apply).
# reboot: Android Auto stopped and the car's hotspot settings back first, then the unit's own
# `OnOffDSICommander ecureset` (BMW's planned restart: mute, ordered stop, settings saved; docs/idrive-reboot.md).
# Installed with the menu app (menu.sh install-aa), it lives in iDrive's Plugins/NbtAad4 folder on the disk and is run
# by the menu app: the program is taken from that folder, settings from its file "settings" (NBT_NAME=value lines), and
# the copy of the car's hotspot settings is kept there too (ap.bak), so a power-off mid-run cannot lose it.
# bt: wireless Android Auto. `--id4-bt run` announces it over Bluetooth and sets the hotspot up, and puts both back on stop.
# CarPlay (nbt-carplay, menu.sh install-carplay) has two processes of its own, which cannot stop Android Auto.
# By cable: the file "connection" in an entry's own folder says wired (its Connection row). Each entry has its own, read when
# it starts. The hotspot is only set up while an entry that is on goes without a cable.
# probe: asks the car about its hotspot, changes nothing. restore: puts the hotspot back if bt could not.
# Parked tests only. car.sh (on the PC) calls it.
D=/dev/shmem
case "$0" in */*) HERE=${0%/*} ;; *) HERE=. ;; esac   # no dirname on the unit
HERE=`cd $HERE && pwd`
BIN=$D/nbt-aad-id4
[ "$HERE" != $D ] && [ -x $HERE/nbt-aad-id4 ] && BIN=$HERE/nbt-aad-id4
PIDF=$D/nbt-aad-id4.pid
BTPID=$D/nbt-aad-id4-bt.pid
BTLOG=$D/nbt-aad-id4-bt.log
CLPID=$D/nbt-aad-id4-cluster.pid   # the directions in the instrument cluster, a process of its own
CLLOG=$D/nbt-aad-id4-cluster.log
APCFG=$D/nbt-aad-id4-ap.cfg      # written by --id4-bt run once the hotspot is ours
APBAK=$D/nbt-aad-id4-ap.bak      # the car's own hotspot settings, there until they are back
if [ "$BIN" != $D/nbt-aad-id4 ]; then
    APBAK=$HERE/ap.bak               # on the disk: survives a power-off mid-run
    NBT_ID4_AP_BAK=$APBAK; NBT_ID4_AP_KEY=$HERE/ap.key; export NBT_ID4_AP_BAK NBT_ID4_AP_KEY
fi
CPBIN=$HERE/nbt-carplay          # CarPlay: the program; without a cable also its Bluetooth link (--id4-bt carplay)
CPCONN=${HERE%/*}/NbtCarPlay4/connection   # says wired: CarPlay by cable
CPSOUND=${HERE%/*}/NbtCarPlay4/sound-bluetooth   # there: music and calls over the car's Bluetooth, not over CarPlay
CPPID=$D/nbt-aad-id4-cp.pid
CPLOG=$D/nbt-aad-id4-cp.log
CPBTPID=$D/nbt-aad-id4-cpbt.pid
CPBTLOG=$D/nbt-aad-id4-cpbt.log
CPCFG=$D/nbt-aad-id4-cp.cfg      # hotspot name and password for nbt-carplay; gone after stop
AAON=$D/nbt-aad-id4.aa-on        # Android Auto is switched on; the word in it: usb, wlan or bt
CPON=$D/nbt-aad-id4.cp-on        # CarPlay is switched on; the word in it: usb or bt
MODEF=$D/nbt-aad-id4.mode        # what nbt-aad was started for: usb, wlan or bt
ANN=$D/nbt-aad-id4.announce      # there: the Bluetooth helper announces Android Auto
LOCK=$D/nbt-aad-id4.lock         # one change at a time: both entries may start with the car
GUARD=$HERE/start.guard          # quick restarts of the head unit in a row (guard)
GUARD1=$D/nbt-aad-id4.guard      # this start of the head unit: ok, blocked or lifted
LM=/opt/sys/bin/LayerManagerControl
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/sys/bin
LD_LIBRARY_PATH=/boot/lib:/lib:/usr/lib:/opt/sys/lib:/opt/mm/lib:/opt/os/lib:/opt/car/lib
export PATH LD_LIBRARY_PATH

# Our own process only: the pid we noted, and only while it still is our program.
running() {
    pid=
    [ -f ${1:-$PIDF} ] && pid=`cat ${1:-$PIDF}`
    [ -n "$pid" ] || return 1
    case "`pidin -p $pid ar 2>/dev/null`" in *nbt-aad-id4*|*nbt-carplay*) return 0 ;; esac
    return 1
}
# Replaces the (sub)shell, so that $! is the program itself.
helper() {
    LD_LIBRARY_PATH=/opt/conn/lib:$LD_LIBRARY_PATH
    NBT_SPP_REREG_S=${NBT_ID4_ANNOUNCE_S:-5}    # announces the service again until the phone asks; the daemon itself never does (0)
    NBT_ID4_AA_FLAG=$ANN
    export LD_LIBRARY_PATH NBT_SPP_REREG_S NBT_ID4_AA_FLAG
    exec $BIN --id4-bt "$1"
}
# The Bluetooth helper has to end by itself: it puts the car's settings back on the way out. Never killed here.
stop_bt() {
    if running $BTPID; then
        kill -TERM $pid
        n=0
        while running $BTPID && [ $n -lt 60 ]; do sleep 1; n=$((n+1)); done
        if running $BTPID; then echo "WARNING: the Bluetooth helper (pid $pid) has not ended after $n s"; return 1; fi
        echo "Bluetooth helper ended after $n s"
    fi
    rm -f $BTPID
    if [ -f $APBAK ]; then echo "WARNING: the hotspot settings of the car are not back: run restore"; return 1; fi
    return 0
}

have_carplay() { [ "$BIN" != $D/nbt-aad-id4 ] && [ -x $CPBIN ]; }
cp_usb() { grep "^usb" $CPON >/dev/null 2>&1; }           # CarPlay is on, by cable
cp_hotspot() { [ -f $CPON ] && ! cp_usb; }                # CarPlay is on, over the hotspot
cp_up() { running $CPPID && { cp_usb || running $CPBTPID; }; }
# In $HERE: it reads the file car.brand there.
start_carplay() {
    stop_carplay
    if cp_usb; then
        ( trap - 0; trap "" 1; cd $HERE; exec $CPBIN --usb --state $HERE/carplay-state --nav $D/nbt-aad-nav.state ) </dev/null >$CPLOG 2>&1 &
        echo $! > $CPPID
        sleep 1
        if cp_up; then echo "CarPlay started, by cable"; return 0; fi
        echo "CarPlay did not start (Android Auto is not affected): see cplog"
        stop_carplay
        return 1
    fi
    sound=--sound; [ -f $CPSOUND ] && sound=
    ( trap - 0; trap "" 1; helper carplay ) </dev/null >$CPBTLOG 2>&1 &
    echo $! > $CPBTPID
    ( trap - 0; trap "" 1; cd $HERE; exec $CPBIN --cfg $CPCFG --state $HERE/carplay-state --nav $D/nbt-aad-nav.state $sound ) </dev/null >$CPLOG 2>&1 &
    echo $! > $CPPID
    sleep 1
    if cp_up; then echo "CarPlay started"; return 0; fi
    echo "CarPlay did not start (Android Auto is not affected): see cplog"
    stop_carplay
    return 1
}
# Both end by themselves: the Bluetooth part takes its services back first.
stop_carplay() {
    for f in $CPPID $CPBTPID; do
        if running $f; then
            kill -TERM $pid
            n=0
            while running $f && [ $n -lt 30 ]; do sleep 1; n=$((n+1)); done
            if running $f; then echo "CarPlay: no answer after $n s: killed"; kill -KILL $pid; fi
        fi
        rm -f $f
    done
    [ -f $D/nbt-carplay-address ] && $CPBIN --address-off   # killed: its second address on the hotspot (--sound)
    rm -f $CPCFG $D/nbt-carplay-*       # its own files in RAM
}

# It clears what it drew on the way out.
stop_cluster() {
    if running $CLPID; then
        kill -TERM $pid
        n=0
        while running $CLPID && [ $n -lt 8 ]; do sleep 1; n=$((n+1)); done
        if running $CLPID; then echo "cluster: no answer after $n s: killed"; kill -KILL $pid; fi
    fi
    rm -f $CLPID
}

# What nbt-aad and the helpers get. $1: usb, wlan or bt; then NBT_NAME=value, after the ones in the file settings.
set_env() {
    how=$1; shift
    NBT_WIRELESS=0                  # usb, wlan: no Bluetooth service, no hotspot changes (wlan = the car calls the phone)
    case "$how" in
    usb)  NBT_USB=1 ;;
    wlan) NBT_USB=0 ;;
    bt)   NBT_USB=0; NBT_WIRELESS=1
          NBT_ID4_BT=1; NBT_BTSPP_DEV=/dev/nbtaa0; NBT_AP_CFG=$APCFG; NBT_SPP_REREG_S=0
          NBT_ALT_WIFI=CARPLAY      # = the hotspot on uap0
          NBT_AP_IF=uap0; NBT_AP_IP=172.16.222.1
          NBT_AA_PORT=8100          # the car's firewall lets the hotspot in on this one, and nothing else uses it
          export NBT_ID4_BT NBT_BTSPP_DEV NBT_AP_CFG NBT_SPP_REREG_S NBT_ALT_WIFI NBT_AP_IF NBT_AP_IP NBT_AA_PORT ;;
    esac
    NBT_VIDEO_DCE=1                 # the iDrive 4 decoder path
    NBT_SCREEN=1280x480
    NBT_VEHICLE=bmw
    NBT_KEEP_PF=1                   # never touch the car's firewall
    NBT_AUDIO_MODE=bt               # sound stays on the phone's Bluetooth link
    NBT_BT_PLAY=0; NBT_BT_REFOCUS=0; NBT_SPEECH=0; NBT_SPEECH_BT=0
    NBT_MIC=0; NBT_VOICE_SCENARIO=0; NBT_LCI_MEDIA=0
    NBT_KOMBI_NAV=0; NBT_KOMBI_LIST=0; NBT_KOMBI_TRACKS=0       # nothing sent to the instrument cluster
    NBT_GESTURE_SNIFF=0; NBT_VOL_OSD=1; NBT_FAVOURITE_PREVIEW=0; NBT_RADIO_TILE=0; NBT_TOUCH_FWD=0
    NBT_CAR_GPS=0; NBT_CAR_SPEED=0; NBT_CAR_GEAR=0; NBT_CAR_PARKING_BRAKE=0   # not passed to the phone; the
                                    # reverse gear rule for the camera stays on
    NBT_KNOB=1                      # the controller drives Android Auto while it is on screen
    NBT_MENU_IDRIVE=1               # MENU leaves Android Auto (no iDrive app here to keep iDrive on a blank page)
    NBT_KEYS_IDRIVE=1               # so do OPTIONS / COM / MEDIA / NAV / MAP: iDrive opens what they say,
                                    # unless the menu's keys row gives MEDIA, TEL and NAV to the phone (as it does at first)
    NBT_KEY_MAP=65540               # the button our decoder calls MAP is TEL on these controllers: the phone app
    DSI_IP_ADDRESS=160.48.199.254   # what iDrive's own programs on hu-omap have
    export NBT_USB NBT_VIDEO_DCE NBT_SCREEN NBT_VEHICLE NBT_KEEP_PF NBT_WIRELESS NBT_AUDIO_MODE NBT_BT_PLAY \
        NBT_BT_REFOCUS NBT_SPEECH NBT_SPEECH_BT NBT_MIC NBT_VOICE_SCENARIO NBT_LCI_MEDIA NBT_KOMBI_NAV NBT_KOMBI_LIST \
        NBT_KOMBI_TRACKS NBT_GESTURE_SNIFF NBT_VOL_OSD NBT_FAVOURITE_PREVIEW NBT_RADIO_TILE NBT_TOUCH_FWD NBT_CAR_GPS \
        NBT_CAR_SPEED NBT_CAR_GEAR NBT_CAR_PARKING_BRAKE NBT_KNOB NBT_MENU_IDRIVE NBT_KEYS_IDRIVE NBT_KEY_MAP DSI_IP_ADDRESS
    # The menu's Settings page, one choice for both phones (picture.size: Android Auto only). The file settings goes over it.
    NBT_DRIVER_SIDE=left
    [ -f $HERE/driver.right ] && NBT_DRIVER_SIDE=right
    case "`cat $HERE/car.brand 2>/dev/null`" in mini) NBT_VEHICLE=mini ;; rr) NBT_VEHICLE=rollsroyce ;; esac
    case "`cat $HERE/picture.size 2>/dev/null`" in
    smallest) NBT_VID_DPI=110; export NBT_VID_DPI ;;
    medium) NBT_VID_DPI=130; export NBT_VID_DPI ;;
    small) NBT_VID_DPI=120; export NBT_VID_DPI ;;        # 140 is what fits best (sdr_builder.cpp); higher = everything bigger
    large) NBT_VID_DPI=150; export NBT_VID_DPI ;;        # at 160 the microphone slid under an app icon (readme.md)
    esac
    export NBT_DRIVER_SIDE
    [ -f $HERE/settings ] && [ "$BIN" != $D/nbt-aad-id4 ] && set -- `grep '^NBT_[A-Z0-9_]*=[^ ]*$' $HERE/settings` "$@"
    for a in "$@"; do
        case "$a" in
        NBT_KEEP_PF=*|NBT_WIRELESS=*) echo "refused: $a"; rm -f $AAON; exit 2 ;;
        NBT_*=*) export "$a" ;;
        *) echo "not a setting: $a"; rm -f $AAON; exit 2 ;;
        esac
    done
    if have_carplay; then NBT_CARPLAY=1; export NBT_CARPLAY; fi   # it listens for CarPlay, on or not
    NBT_NAV_STATE=$D/nbt-aad-nav.state; NBT_CLUSTER_DIR=$HERE
    NBT_STEP_FILE=$D/nbt-aad-step       # what the connection is doing, for the menu's status line
    NBT_AA_SWITCH=$AAON     # no such file: nbt-aad takes no Android Auto phone
    export NBT_NAV_STATE NBT_CLUSTER_DIR NBT_AA_SWITCH NBT_STEP_FILE
}

# One change at a time. Gone after a restart of the unit (RAM); one left by a killed aa.sh is taken away.
lock() {
    n=0; gone=0
    while [ $n -lt 150 ]; do
        ( set -C; echo $$ > $LOCK ) 2>/dev/null && { trap 'rm -f $LOCK' 0; return 0; }
        n=$((n+1)); sleep 1
        o=`cat $LOCK 2>/dev/null`
        [ -n "$o" ] && case "`pidin -p $o ar 2>/dev/null`" in *aa.sh*) continue ;; esac
        rm -f $LOCK; gone=$((gone+1))
        [ $gone -ge 3 ] && { echo "no lock possible: going on without"; return 0; }
    done
    echo "another start or stop has not ended after $n s"
    exit 1
}
wanted() { [ -f $AAON ] || [ -f $CPON ]; }

start_bt() {
    ( trap - 0; trap "" 1; helper run ) </dev/null >$BTLOG 2>&1 &
    echo $! > $BTPID
    n=0
    while [ $n -lt 90 ] && wanted; do      # switched off again meanwhile: no longer waited for
        sleep 1; n=$((n+1))
        grep "Id4Bt. ready" $BTLOG >/dev/null 2>&1 && break
        running $BTPID || break
    done
    if wanted && grep "Id4Bt. ready" $BTLOG >/dev/null 2>&1 && running $BTPID; then echo "Bluetooth and hotspot ready after $n s"; return 0; fi
    echo "Bluetooth start failed:"; cat $BTLOG; stop_bt; return 1
}
start_daemon() {
    echo $how > $MODEF
    ( trap - 0; trap "" 1; exec $BIN </dev/null >/dev/null 2>&1 ) &
    echo $! > $PIDF
    sleep 3
    if running; then echo "started, pid $pid"; else echo "it ended at once: see the log"; return 1; fi
    # waits without sending anything while the menu's Cluster row is off (no file cluster.type)
    stop_cluster
    ( trap - 0; trap "" 1; exec $BIN --id4-cluster </dev/null >$CLLOG 2>&1 ) &
    echo $! > $CLPID
}
stop_daemon() {
    stop_cluster
    if running; then
        kill -TERM $pid
        n=0
        while running && [ $n -lt 15 ]; do sleep 1; n=$((n+1)); done
        if running; then echo "no answer after $n s: killed"; kill -KILL $pid; sleep 1
        else echo "stopped after $n s"; fi
    else
        echo "not running"
    fi
    rm -f $PIDF $MODEF
}
stop_all() {
    rm -f $AAON $CPON $ANN
    stop_carplay
    stop_daemon
    stop_bt
}
# An Android Auto phone is on right now (the last word of nbt-aad's record).
aa_phone() {
    [ -f $D/nbt-aad-state ] || return 1
    read st rest < $D/nbt-aad-state
    [ "$st" = connected ] || return 1
    case "$rest" in *" aa") return 0 ;; esac
    return 1
}
# Makes the car match the two switches, touching only what has to change: CarPlay going on or off leaves an Android Auto
# session alone, and the other way round. More words: NBT_NAME=value.
apply() {
    if ! wanted; then stop_all; return $?; fi
    aa=
    [ -f $AAON ] && aa=`cat $AAON`
    set_env ${aa:-bt} "$@"
    cd $D
    if [ "$aa" = bt ]; then echo on > $ANN; else rm -f $ANN; fi
    [ -f $CPON ] || stop_carplay
    if running && [ "`cat $MODEF 2>/dev/null`" != $how ]; then stop_daemon; fi
    if [ "$aa" = bt ] || cp_hotspot; then
        running $BTPID || start_bt || return 1
    else
        stop_bt || return 1
    fi
    running || start_daemon || return 1
    if [ -f $CPON ]; then
        if cp_up; then :; else start_carplay || { rm -f $CPON; return 1; }; fi
    fi
    return 0
}
# $1: the switch of the one that could not start. The other one goes on if it can.
failed() {
    rm -f $1
    if wanted; then apply; else stop_all; fi
    exit 1
}
# Restart guard, as the NBT's: a head unit that restarts again and again with a phone connected would never get out of it,
# if we start with the car. A start counts once a phone is there and is forgotten when the unit still runs 3 minutes later.
# After 3 in a row "Start with the car" is left out once; the next start of the unit tries again, and Open or Restart in
# the menu start it at once. "Reboot head unit" does not count. Off: the file start.guard.off next to this script.
guard() {
    if [ -f $GUARD1 ]; then
        case "`cat $GUARD1`" in blocked) echo "restart guard: not in this start of the head unit"; return 1 ;; esac
        return 0
    fi
    [ -f $GUARD.off ] && return 0
    fast=0
    [ -f $GUARD ] && read fast rest < $GUARD
    case "$fast" in ''|*[!0-9]*) fast=0 ;; esac
    if [ $fast -ge 3 ]; then
        echo 0 > $GUARD; echo blocked > $GUARD1
        echo "restart guard: 3 quick restarts in a row with a phone, not started with the car this time"
        return 1
    fi
    echo ok > $GUARD1
    (   trap - 0; trap "" 1
        until phone_on; do sleep 3; done
        keep $((fast+1))
        sleep ${NBT_GUARD_S:-180}
        keep 0
    ) </dev/null >/dev/null 2>&1 &
    return 0
}
phone_on() { [ -f $D/nbt-aad-state ] && read st rest < $D/nbt-aad-state && [ "$st" = connected ]; }
keep() { [ -f $GUARD1 ] && { echo $1 > $GUARD; sync; } 2>/dev/null; }   # on the disk at once, if the unit has the command
guard_lift() { [ -f $GUARD1 ] && echo lifted > $GUARD1; return 0; }       # the driver asked for it
aa_start() {   # usb|wlan|bt [NBT_NAME=value ...]
    h=$1
    # the menu's Connection row: the file "connection" says wired
    if [ "$h" = bt ] && [ "$BIN" != $D/nbt-aad-id4 ] && grep "^wired" $HERE/connection >/dev/null 2>&1; then h=usb; fi
    case "$h" in usb|wlan|bt) ;; *) echo "start usb, start wlan or start bt"; exit 2 ;; esac
    shift
    if [ -f $AAON ] && running; then echo "already running, pid $pid"; exit 1; fi
    echo $h > $AAON
    apply "$@" || failed $AAON
}
cp_start() {
    have_carplay || { echo "nbt-carplay is not in $HERE"; exit 1; }
    if [ -f $CPON ] && running && running $CPPID; then echo "already running, pid $pid"; exit 1; fi
    if grep "^wired" $CPCONN >/dev/null 2>&1; then echo usb > $CPON; else echo bt > $CPON; fi
    apply || failed $CPON
}
cp_stop() { apply; }
# First the service goes, then the phone: the other way round it is back before the service is gone (seen 2026-12-15).
unannounce() {
    [ -f $ANN ] || return 0
    rm -f $ANN
    n=0
    while running $BTPID && [ $n -lt 5 ]; do
        sleep 1; n=$((n+1))
        case "`grep 'Android Auto switched' $BTLOG 2>/dev/null | tail_1`" in *" off: "*) return 0 ;; esac
    done
}
tail_1() { l=; while read -r x; do l=$x; done; echo "$l"; }   # the unit has no tail
aa_stop() {
    unannounce
    if wanted && aa_phone; then stop_daemon; fi     # its phone has to go; CarPlay is not connected then
    apply
}

case "$1" in
start)      guard_lift; lock; shift; aa_start "$@" ;;
stop)       rm -f $AAON; lock; rm -f $AAON; aa_stop || exit 1 ;;
restart)
    guard_lift
    lock
    rm -f $AAON
    if wanted; then unannounce; stop_daemon; else stop_all; fi
    aa_start bt
    ;;
later)
    sleep ${2:-20}
    lock
    if [ -f $AAON ]; then echo "already running"; exit 0; fi
    guard || exit 0
    aa_start bt
    ;;
cp-start)   guard_lift; lock; cp_start ;;
cp-stop)    rm -f $CPON; lock; rm -f $CPON; cp_stop || exit 1 ;;
cp-restart)
    guard_lift
    lock
    rm -f $CPON
    if wanted; then stop_carplay; else stop_all; fi
    cp_start
    ;;
cp-later)
    sleep ${2:-20}
    lock
    if [ -f $CPON ]; then echo "already running"; exit 0; fi
    guard || exit 0
    cp_start
    ;;
stop-all)   rm -f $AAON $CPON; lock; stop_all || exit 1 ;;
reboot)
    if pidin ar 2>/dev/null | grep -i '[s]wdl' >/dev/null; then echo "a software update is running: no reboot"; exit 1; fi
    rm -f $AAON $CPON
    lock
    stop_all || { echo "stop failed: no reboot"; exit 1; }
    if [ -f $APBAK ]; then echo "the car's hotspot settings are not back: no reboot"; exit 1; fi
    rm -f $GUARD1; echo 0 > $GUARD          # asked for: does not count
    for t in /opt/car/bin/OnOffDSICommander /opt/core/bin/OnOffDSICommander; do
        [ -x $t ] && { echo "reboot: $t ecureset"; exec $t ecureset; }
    done
    for t in /opt/car/bin/OnOffDSICommander /opt/core/bin/OnOffDSICommander; do   # on the Evo it is on hu-jacinto
        # /opt is a link there (-> /mnt/application/opt), which does not resolve over /net
        [ -x /net/hu-jacinto$t ] || [ -x /net/hu-jacinto/mnt/application$t ] || continue
        { echo "reboot: on hu-jacinto $t ecureset"; exec on -f /net/hu-jacinto $t ecureset; }
    done
    echo "OnOffDSICommander not found: no reboot"; exit 1
    ;;
probe|restore)
    if running $BTPID; then echo "stop first"; exit 1; fi
    ( helper $1 ) </dev/null
    exit $? ;;
btlog) cat $BTLOG ;;
clusterlog) cat $CLLOG ;;
cplog) cp_usb || cat $CPBTLOG; cat $CPLOG ;;
status)
    if running; then pidin -p $pid ar; else echo "not running"; fi
    if running $BTPID; then pidin -p $pid ar; fi
    for f in $CLPID $CPPID $CPBTPID; do running $f && pidin -p $pid ar; done
    [ -f $APBAK ] && echo "the hotspot has our settings"
    pidin in
    $LM get layer 0x80000000
    ls -d /opt/aa /var/opt/aa 2>/dev/null && echo "WARNING: files outside RAM"
    ;;
clean)
    if running || running $BTPID || running $CLPID || running $CPPID || running $CPBTPID; then echo "still running: stop first"; exit 1; fi
    if [ -f $APBAK ]; then echo "the hotspot settings of the car are not back: run restore first"; exit 1; fi
    # Every file name the program uses in RAM, and the files we copied.
    rm -f $D/nbt-aad-* $D/nbt-aa-* $D/nbt-carplay-* $D/nbt-aad.log $D/aa.sh
    echo "left in RAM:"; ls $D | while read f; do case "$f" in nbt-aa*|aa.sh) echo "$f" ;; esac; done
    ls -d /opt/aa /var/opt/aa 2>/dev/null && echo "WARNING: files outside RAM"
    ;;
*)  echo "start usb|wlan|bt [NBT_NAME=value ...], restart, later <s>, cp-start, cp-stop, cp-restart, cp-later <s>, stop-all, reboot, probe, stop, restore, btlog, clusterlog, cplog, status, clean"; exit 2 ;;
esac
exit 0
