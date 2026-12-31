#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Host tests of nbt-carplay. CPDEPS: folder with mbedtls/, monocypher/ and lwip/ (tools/nosdk/build-carplay.sh). Their
# objects are kept in CPOBJ (default /tmp/nbt-cp-obj). Needs gcc, g++, Python 3.8+ with "cryptography"; the cable part also
# unshare, ip and /dev/net/tun (no root), the sound part ffmpeg. Without PART: all of them at the same time, each with a network
# and serial lines of its own (about 2 min). PART: wireless, slow, sound, air, units, car, cable, ours, wired, or the USB Wi-Fi stick's: wifi (nbt-wifi's
# parts), stick (all of it, from the air to nbt-carplay).
set -e
me=$(realpath "$0")
part() { p=$1; shift; "$p" "$@" > "$t/part.log" 2>&1 || { echo "FAIL: ${p##*/}"; tail -30 "$t/part.log"; exit 1; }; echo "${p##*/}: $(tail -1 "$t/part.log")"; }
cd "$(dirname "$0")/.."
: "${CPDEPS:?folder with mbedtls/, monocypher/ and lwip/}"
O=${CPOBJ:-/tmp/nbt-cp-obj}; mkdir -p "$O/stick" "$O/relay"
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
I=(-Isrc/carplay -I"$CPDEPS/mbedtls/include" -I"$CPDEPS/mbedtls/library" -I"$CPDEPS/monocypher" -I"$CPDEPS/monocypher/optional"
   -Isrc/carplay/lwip_port -I"$CPDEPS/lwip/include" -Itests/qnx_usb -DCP_NET_TWO)
F="-O1 -g -std=gnu99 -D_GNU_SOURCE"
QI=$(printf "'%s' " "${I[@]}")   # for the lines below that a shell reads again: the folder's name has spaces
o=$CPDEPS/opus f=$CPDEPS/faad2
if [ $# = 0 ]; then   # the libraries once, then every part
cc() { echo "[ -s '$O/$1.o' ] && [ '$O/$1.o' -nt '$2' ] || gcc -w $3 -c -o '$O/$1.o' '$2'"; }   # OBJECT SOURCE FLAGS: a line for xargs
{
for s in "$CPDEPS"/mbedtls/library/*.c "$CPDEPS"/monocypher/*.c "$CPDEPS"/monocypher/optional/*.c; do cc "$(basename "$s" .c)" "$s" "$F $QI"; done
L=$CPDEPS/lwip; for s in "$L"/api/{api_lib,api_msg,err,netbuf,sockets,tcpip}.c "$L"/core/*.c "$L"/core/ipv6/*.c "$L"/netif/ethernet.c src/carplay/lwip_port/sys_arch.c; do
    [ "$O/lib.a" -nt src/carplay/lwip_port/lwipopts.h ] || rm -f "$O/lw_$(basename "$s" .c).o"
    cc "lw_$(basename "$s" .c)" "$s" "$F -funsigned-char -fsanitize=alignment -fno-sanitize-recover=alignment $QI"
done
# the stick's lwIP (tools/nosdk/build-carplay.sh): IPv4 too, joined to one object below
for s in "$L"/api/{api_lib,api_msg,err,netbuf,sockets,tcpip}.c "$L"/core/*.c "$L"/core/ipv4/*.c "$L"/core/ipv6/*.c "$L"/netif/ethernet.c src/carplay/lwip_port/sys_arch.c; do
    [ "$O/stick/stick.o" -nt src/wifi/lwip_port/lwipopts.h ] || rm -f "$O/stick/$(basename "$s" .c).o"
    cc "stick/$(basename "$s" .c)" "$s" "-Isrc/wifi/lwip_port $F -fno-common -funsigned-char -fsanitize=alignment -fno-sanitize-recover=alignment $QI"
done
for s in "$L"/api/{api_lib,api_msg,err,netbuf,sockets,tcpip}.c "$L"/core/*.c "$L"/core/ipv4/*.c "$L"/netif/ethernet.c src/carplay/lwip_port/sys_arch.c; do   # nbt-wifi's
    cc "relay/$(basename "$s" .c)" "$s" "-DLWIP_IPV6=0 -Isrc/wifi/lwip_port $F -funsigned-char -fsanitize=alignment -fno-sanitize-recover=alignment $QI"
done
for s in "$o"/celt/*.c "$o"/silk/*.c "$o"/silk/float/*.c "$o"/src/*.c; do
    case "$s" in */opus_custom_demo.c|*/opus_compare.c|*/opus_demo.c|*/repacketizer_demo.c) continue ;; esac
    cc "op_$(basename "$s" .c)" "$s" "-O2 -DOPUS_BUILD -DUSE_ALLOCA -DHAVE_LRINTF -DHAVE_LRINT -I'$o/include' -I'$o/celt' -I'$o/silk' -I'$o/silk/float'"
done
for s in "$f"/libfaad/*.c; do
    cc "fa_$(basename "$s" .c)" "$s" "-O2 -DFIXED_POINT -DLC_ONLY_DECODER -DDISABLE_SBR -DHAVE_INTTYPES_H=1 -DHAVE_MEMCPY=1 -DHAVE_STRING_H=1 -DHAVE_STRINGS_H=1 -DHAVE_SYS_STAT_H=1 \
-DHAVE_SYS_TYPES_H=1 -DHAVE_LRINTF=1 -DPACKAGE_VERSION='\"2.11.2\"' -I'$f/include' -I'$f/libfaad'"
done
} | tr '\n' '\0' | xargs -0 -P 10 -I{} bash -c '{}'
echo "libraries: ${SECONDS} s"
rm -f "$O"/stick/{stick,cp_net_lwip,cp_wifi,wifi_link,wifi_relay_car}.o
for s in src/carplay/cp_net_lwip.c src/carplay/cp_wifi.c src/wifi/wifi_link.c src/wifi/wifi_relay_car.c; do
    gcc -Isrc/wifi/lwip_port $F -Wall -Wextra -DCP_NET_STICK -DCP_RAM='"/tmp/nbt-cp-stick-"' -fno-common -funsigned-char -fsanitize=alignment -fno-sanitize-recover=alignment "${I[@]}" -c -o "$O/stick/$(basename "$s" .c).o" "$s"
done
ld -r -o "$O/stick/stick.o" "$O"/stick/*.o
objcopy -w --keep-global-symbol='stick_*' --keep-global-symbol='wifi_link_*' "$O/stick/stick.o"
rm -f "$O/lib.a"; ar rcs "$O/lib.a" "$O"/*.o "$O/stick/stick.o"
l=$(mktemp -d); bad=0
# Serial lines of its own for each part too: one that is closed gives its number to the next, and another part's car would open that.
own='ip link set lo up; mount -t devpts -o newinstance,ptmxmode=0666 devpts /dev/pts && mount --bind /dev/pts/ptmx /dev/ptmx || exit 1;'
for p in wireless slow sound air units car cable ours wired wifi stick; do unshare -Urnm bash -c "$own"' exec bash "$@"' - "$me" $p > "$l/$p" 2>&1 & echo $! > "$l/$p.pid"; done
for p in wireless slow sound air units car cable ours wired wifi stick; do
    if wait "$(cat "$l/$p.pid")"; then echo "== $p: OK ($(grep -c "^OK" "$l/$p") checks, $(tail -1 "$l/$p"))"; else echo "== $p: FAIL"; tail -${LINES_BAD:-70} "$l/$p"; bad=1; fi
done
rm -rf "$l"; [ $bad = 0 ] && echo "test_carplay_host: OK (${SECONDS} s)"; exit $bad
fi
I+=(-I"$o/include" -I"$f/include")
# -funsigned-char, and the alignment checks above: as on the unit (ARM); the cable parts come from the x86 NBT
S="-funsigned-char -fsanitize=address,undefined -fno-sanitize-recover=undefined -DCP_RAM=\"$t/ram-\" -DNIGHT_FILE=\"$t/ram-night\""
common="src/carplay/cp_airplay.c src/carplay/cp_audio.c src/carplay/cp_bplist.c src/carplay/cp_btaddr.c src/carplay/cp_codec.c src/carplay/cp_crypto.c
        src/carplay/cp_iap2_air.c src/carplay/cp_input.c src/carplay/cp_link.c src/carplay/cp_mic.c src/carplay/cp_net_posix.c src/carplay/cp_net_lwip.c src/carplay/cp_net_two.c src/carplay/cp_screen.c src/carplay/cp_util.c"
case $1 in wireless|slow|sound|air|cable|ours|stick)
gcc $F $S -Wall -Wextra "${I[@]}" -o "$t/nbt-carplay" src/carplay/nbt_carplay_id4.c src/carplay/cp_iap2.c \
    src/carplay/cp_wired.c src/carplay/cp_usb.c src/carplay/cp_power.c src/carplay/cp_lockdown.c src/carplay/cp_ncm.c src/carplay/cp_loc_feed.c src/carplay/cp_location.c tests/carplay_fake_acp.c tests/carplay_fake_usb.c \
    $common "$O/lib.a" -lpthread -ldl -lm
g++ -std=gnu++0x -Wall -g -Isrc -Iinclude -o "$t/link" tests/carplay_link_host.cpp src/carplay_link.cpp -lpthread ;;
esac
case $1 in
wireless) python3 tests/test_carplay_wireless.py "$t/nbt-carplay" "$t/link" ;;
slow) python3 tests/test_carplay_slow.py "$t/nbt-carplay" "$t/link" ;;   # an iPhone that falls behind, or reads nothing
air)   # the iPhone's data link inside the session
mkdir "$t/a2i"; gcc $F -shared -fPIC -Isrc/carplay -o "$t/a2i/liba2i_client.so" tests/fake_a2i.c -lm
python3 tests/test_carplay_air.py "$t/nbt-carplay" "$t/link" "$t/a2i" "$t/ram-" ;;
sound)   # --sound: CarPlay's own sound and calls
mkdir "$t/a2i"; gcc $F -shared -fPIC -Isrc/carplay -o "$t/a2i/liba2i_client.so" tests/fake_a2i.c -lm
gcc -Dmain=car_main $F $S "${I[@]}" -c -o "$t/car_main.o" src/carplay/nbt_carplay_id4.c   # next / previous: cp_audio.c is part of the test
gcc $F $S -Wall -Wextra "${I[@]}" -o "$t/skip-test" src/carplay/test_skip_host.c "$t/car_main.o" src/carplay/cp_iap2.c \
    src/carplay/cp_wired.c src/carplay/cp_usb.c src/carplay/cp_power.c src/carplay/cp_lockdown.c src/carplay/cp_ncm.c src/carplay/cp_loc_feed.c src/carplay/cp_location.c tests/carplay_fake_acp.c tests/carplay_fake_usb.c \
    ${common/src\/carplay\/cp_audio.c/} "$O/lib.a" -lpthread -ldl -lm
part "$t/skip-test"
for w in 0 1; do gcc $F $S -DWL=$w "${I[@]}" -Wno-unused-function -o "$t/silence-test$w" src/carplay/test_silence_host.c -lpthread -lm; done   # no old silence before the next music
part "$t/silence-test0" & w0=$!; part "$t/silence-test1"; wait $w0
gcc $F "${I[@]}" -o "$t/opus" tests/opus_tool.c src/carplay/cp_codec.c "$O/lib.a" -lpthread -lm
python3 tests/test_carplay_sound_host.py "$t/nbt-carplay" "$t/link" "$t/opus" "$t/a2i" "$t/ram-" ;;
units)
gcc $F $S -Isrc/carplay/test_codec_stub -Isrc/carplay -o "$t/codec-test" src/carplay/test_codec_host.c -lm
part "$t/codec-test"
# tests of single parts: chip answers, plists, keys, sending over USB, the rate converter
P="src/carplay/cp_crypto.c src/carplay/cp_bplist.c src/carplay/cp_util.c"; mkdir "$t/acp"
sed -n '/^static void done(/,/^int usb_send(/p' src/carplay/cp_usb.c | sed '$d' > "$t/part.inc"; sed -n '/^int usb_send(/,/^}/p' src/carplay/cp_usb.c >> "$t/part.inc"
gcc $F $S "${I[@]}" -o "$t/acp-test" src/carplay/test_acp_host.c $P "$O/lib.a" -lpthread
part "$t/acp-test" "$t/acp"
gcc $F $S "${I[@]}" -o "$t/bplist-test" src/carplay/test_bplist_host.c src/carplay/cp_bplist.c "$O/lib.a" -lpthread
part "$t/bplist-test"
gcc $F $S -DLOG_MAX=60000 -Wall -Wextra "${I[@]}" -o "$t/util-test" src/carplay/test_util_host.c $P "$O/lib.a" -lpthread
part "$t/util-test" "$t"
gcc $F $S -Wall -Wextra "${I[@]}" -UCP_NET_TWO -o "$t/places-test" src/carplay/test_places_host.c $P "$O/lib.a" -lpthread   # one port for everything
part "$t/places-test"
gcc $F $S -Wall -Wextra -o "$t/address-test" tests/test_own_address.c
part "$t/address-test"
gcc $F $S -Wall -Wextra "${I[@]}" -o "$t/annexb-test" src/carplay/test_annexb_host.c
part "$t/annexb-test"
gcc $F $S "${I[@]}" -o "$t/input-test" src/carplay/test_input_host.c -lpthread
part "$t/input-test"
gcc $F $S "${I[@]}" -I"$t" -o "$t/send-test" src/carplay/test_usb_send_host.c -lpthread
part "$t/send-test"
gcc $F $S -Wno-unused-function "${I[@]}" -o "$t/usb-test" src/carplay/test_usb_host.c -lpthread   # reads on a slow link
ASAN_OPTIONS=detect_leaks=0 part "$t/usb-test"
gcc $F $S -Wall "${I[@]}" -o "$t/btaddr-test" src/carplay/test_btaddr_host.c src/carplay/cp_btaddr.c   # the car's Bluetooth address
part "$t/btaddr-test"
gcc $F "${I[@]}" -o "$t/hq-test" src/carplay/test_hq_resample_host.c -lpthread -lm
part "$t/hq-test"
# /dev/shmem has no rename: file_write is for the disk only (state_write), what goes into RAM is ram_write's
if grep -n "[^_]file_write(" src/carplay/cp_*.[ch] src/carplay/nbt_carplay_id4.c | grep -v "/cp_util.c:\|/cp.h:"; then echo "file_write in a RAM place: FAIL"; exit 1; fi
;;
car)   # what is the car's: its position for the iPhone, the microphone for calls, the calls for the cluster
for w in "" -DWIRELESS; do   # the car's position for the iPhone
gcc $F $S $w -DCAR_FILE="\"$t/car\"" -Wall "${I[@]}" -o "$t/car-gps-test" src/carplay/test_car_gps_host.c src/carplay/cp_loc_feed.c src/carplay/cp_location.c -lpthread -lm
rm -f "$t/car"; part "$t/car-gps-test"
done
gcc $F $S -Wall "${I[@]}" -o "$t/mic-test" src/carplay/test_mic_host.c -lpthread   # the microphone for calls
part "$t/mic-test"
for w in "" -DWIRELESS; do   # the iPhone's calls for the cluster
gcc $F $S $w -DCAR_FILE="\"$t/car\"" -Wall -Wno-unused-function "${I[@]}" -o "$t/phone-test" src/carplay/test_phone_host.c src/carplay/cp_loc_feed.c src/carplay/cp_location.c -lpthread -lm
part "$t/phone-test"
done
;;
wifi)   # the parts of nbt-wifi: WPA2, DHCP, the access point, the link's queue, the USB side; whose a frame is; one driver with its chip
W="-Itests/wifi/usb -Isrc/wifi -Isrc/wifi/rtwn"; A="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
gcc $F $A "${I[@]}" $W -o "$t/wifi-units" tests/wifi/test_wifi_host.c src/wifi/wifi_crypto.c src/wifi/wifi_ap.c src/wifi/wifi_dhcp.c src/wifi/wifi_link.c src/wifi/wifi_conf.c "$O/lib.a" -lpthread
part "$t/wifi-units"
awk '/^#define LINKQ \(/{p=1} /the largest buffer the stack gives/{p=0} p' src/wifi/nbt_wifi.c > "$t/link.inc"
gcc $F $A -w -I"$t" $W -o "$t/link-queue" tests/wifi/test_link_queue_host.c src/wifi/wifi_link.c -lpthread
part "$t/link-queue"
python3 firmware/make_pack.py "$t"; mkdir "$t/plug-fw"   # all adapters' firmware in one file
awk '/^#define FIRMWARE_PACK/{p=1} p; p&&/^} FIRMWARE/{r=1} r&&/};$/{p=r=0}' src/wifi/nbt_wifi.c > "$t/firmware.inc"
awk '/^static unsigned char\* fw_checked/{p=1} /^static int make_passphrase/{p=0} p' src/wifi/nbt_wifi.c >> "$t/firmware.inc"
gcc $F $A -Wall -I"$t" "${I[@]}" -o "$t/firmware" tests/wifi/test_firmware_host.c "$O/lib.a" -lpthread
part "$t/firmware" firmware/wifi "$t/wifi-firmware.pack" "$t/plug-fw"
gcc $F $A -w $W -o "$t/stick-face" tests/wifi/test_stick_face_host.c -lpthread; part "$t/stick-face"
gcc $F $A -w $W -o "$t/stick-read" tests/wifi/test_stick_read_host.c -lpthread; part "$t/stick-read"
for d in rtw88 rtw89 mt76; do   # a stick that hangs: each family's USB code, its names kept apart (they are Linux's in all three)
    L="${F/_GNU/_DEFAULT} -Dclock_gettime=t_clock -Dusleep=t_usleep -D__LITTLEENDIAN__ -w -funsigned-char -fno-strict-aliasing -include asm-generic/errno.h -Isrc/wifi/$d -Isrc/wifi/$d/stub -Isrc/wifi -Itests/wifi"
    gcc $L -c -o "$t/hang1.o" tests/wifi/hang_$d.c
    u=; [ $d != mt76 ] || { u=$t/hang2.o; gcc $L -c -o "$u" src/wifi/mt76/usb.c; }
    ld -r -o "$t/hang_$d.o" "$t/hang1.o" $u; objcopy --keep-global-symbol=fam_$d "$t/hang_$d.o"
done
gcc $F -Dclock_gettime=t_clock -Dusleep=t_usleep -w $W -Itests/wifi -no-pie -Wl,--unresolved-symbols=ignore-all -o "$t/stick-hang" tests/wifi/test_stick_hang_host.c "$t"/hang_*.o -lpthread
part "$t/stick-hang"   # the rest of the drivers is not linked in: not reached
gcc $F $A -Wall $W -Isrc/carplay -o "$t/frames" tests/wifi/test_frames_host.c; part "$t/frames"
gcc $F -w -fsanitize=address,undefined -fno-sanitize=shift $W -o "$t/r88eu" tests/wifi/test_r88eu_host.c -lpthread
part "$t/r88eu" firmware/wifi/rtl8188eufw.bin; ! grep "misaligned" "$t/part.log" ;;
stick)
gcc $F -w -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-sanitize=shift -DLWIP_IPV6=0 -DWIFI_AP_FILE="\"$t/ap\"" -Isrc/wifi/lwip_port "${I[@]}" -Isrc/wifi -Isrc/wifi/rtwn \
    -o "$t/nbt-wifi" $(ls src/wifi/*.c src/wifi/rtwn/*.c | grep -v "/wifi_usb.c") tests/wifi/fake_stick.c "$O"/relay/*.o "$O/lib.a" -lpthread
python3 firmware/make_pack.py "$t/pack"
AP_FILE=$t/ap python3 tests/test_wifi_air.py "$t/nbt-wifi" "$t/nbt-carplay" "$t/link" "$t/pack" "$t/ram-" ;;
cable)
gcc $F $S "${I[@]}" -o "$t/ncm" src/carplay/test_ncm_host.c src/carplay/cp_ncm.c src/carplay/cp_net_lwip.c src/carplay/cp_net_posix.c \
    src/carplay/cp_net_two.c src/carplay/cp_util.c "$O/lib.a" -lpthread -lm
"$t/ncm" > "$t/ncm.log" 2>&1 || { echo "FAIL: ncm"; tail -30 "$t/ncm.log"; exit 1; }
tail -3 "$t/ncm.log"
mkdir "$t/a2i"; gcc $F -shared -fPIC -Isrc/carplay -o "$t/a2i/liba2i_client.so" tests/fake_a2i.c -lm
python3 tests/test_carplay_cable.py "$t/nbt-carplay" "$t/link" "$t/ram-" "$t/a2i" ;;
ours)   # wireless with everything of ours: the Bluetooth helper, main.cpp's CarPlay part, VideoManager and the decoder code
{ grep '^static nbt::ScreenNav g_screenNav;\|^static bool screenPicture(' src/main.cpp; sed -n '/^static void onVideoFrame(/,/^}/p' src/main.cpp; sed -n '/^\/\/ ---- CarPlay (/,/^static void onUsbConnected/p' src/main.cpp | sed '$d'; } > "$t/carplay_main_part.inc"
[ "$(grep -c '^static .*onCarplay' "$t/carplay_main_part.inc")" = 5 ]
SAN="-fsanitize=address,undefined"
g++ -std=gnu++0x -Wall -g $SAN -DNBT_HOST_TEST -I"$t" -Itests -Itests/qnx_stub -Isrc -Iinclude -o "$t/main" tests/carplay_main_host.cpp src/carplay_link.cpp src/most/client.cpp tests/fake_dsi_client.cpp src/cluster/screen_nav.cpp \
    src/aa_session.cpp src/aa_cryptor.cpp src/crash_handler.cpp src/sdr_builder.cpp -lssl -lcrypto -lpthread -lm
mkdir "$t/ram"; H="-std=gnu++0x -Wall -DNBT_HOST_TEST -Isrc -Iinclude -DNBT_ID4_RAM=\"$t/ram\" -DNBT_ID4_DEV=\"$t/ram\""
g++ $H -o "$t/helper" tests/test_id4_bt.cpp src/id4_bt.cpp src/wireless_setup.cpp src/gcf_client.cpp -ldl -lpthread
g++ $H -shared -fPIC -o "$t/libsac.so" tests/fake_sac.cpp src/gcf_client.cpp -ldl -lpthread
echo | g++ -shared -fPIC -x c++ - -o "$t/libtools_common.so"
LD_LIBRARY_PATH=$t FAKE_LOG=$t/calls python3 tests/test_carplay_wireless.py "$t/nbt-carplay" "$t/main" "$t/helper" "$t/ram" ;;
wired)   # the wired program's own test: the parts it shares must still do the same
sed -n '/^static void\* watch(/,/^}/p' src/carplay/cp_wired.c > "$t/watch.inc"
gcc $F $S "${I[@]}" -I"$t" -o "$t/airplay" src/carplay/test_airplay_host.c $common "$O/lib.a" -lpthread -ldl -lm
mkdir "$t/audio"; mkfifo "$t/in"
"$t/airplay" "$t/state" "$t/dump" "$t/in" "$t/audio" > "$t/log" 2>&1 & p=$!
sleep 1
python3 tests/carplay_test.py "$t/dump" "$t/in" "$t/audio" || { tail -30 "$t/log"; kill $p; exit 1; }
kill $p; wait $p || true
mkfifo "$t/in2"   # the next session after one that ended in a call, with Siri at work, or while the next was connecting
python3 tests/test_carplay_again.py "$t/airplay" "$t/state2" "$t/dump2" "$t/in2" "$t/audio" "$t/ram-" ;;
esac
echo "$1: OK (${SECONDS} s)"
