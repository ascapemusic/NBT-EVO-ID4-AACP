#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Host tests of nbt-carplay. CPDEPS: folder with mbedtls/, monocypher/ and lwip/ (tools/nosdk/build-carplay.sh). Their
# objects are kept in CPOBJ (default /tmp/nbt-cp-obj). Needs gcc, g++, Python 3.8+ with "cryptography"; the cable part also
# unshare, ip and /dev/net/tun (no root), the sound part ffmpeg. Without PART: all of them at the same time, each in a network
# of its own (about 2 min). PART: wireless, slow, sound, units, cable, ours or wired.
set -e
me=$(realpath "$0")
part() { p=$1; shift; "$p" "$@" > "$t/part.log" 2>&1 || { echo "FAIL: ${p##*/}"; tail -30 "$t/part.log"; exit 1; }; echo "${p##*/}: $(tail -1 "$t/part.log")"; }
cd "$(dirname "$0")/.."
: "${CPDEPS:?folder with mbedtls/, monocypher/ and lwip/}"
O=${CPOBJ:-/tmp/nbt-cp-obj}; mkdir -p "$O"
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
for s in "$o"/celt/*.c "$o"/silk/*.c "$o"/silk/float/*.c "$o"/src/*.c; do
    case "$s" in */opus_custom_demo.c|*/opus_compare.c|*/opus_demo.c|*/repacketizer_demo.c) continue ;; esac
    cc "op_$(basename "$s" .c)" "$s" "-O2 -DOPUS_BUILD -DUSE_ALLOCA -DHAVE_LRINTF -DHAVE_LRINT -I'$o/include' -I'$o/celt' -I'$o/silk' -I'$o/silk/float'"
done
for s in "$f"/libfaad/*.c; do
    cc "fa_$(basename "$s" .c)" "$s" "-O2 -DFIXED_POINT -DHAVE_INTTYPES_H=1 -DHAVE_MEMCPY=1 -DHAVE_STRING_H=1 -DHAVE_STRINGS_H=1 -DHAVE_SYS_STAT_H=1 \
-DHAVE_SYS_TYPES_H=1 -DHAVE_LRINTF=1 -DPACKAGE_VERSION='\"2.11.2\"' -I'$f/include' -I'$f/libfaad'"
done
} | tr '\n' '\0' | xargs -0 -P 10 -I{} bash -c '{}'
echo "libraries: ${SECONDS} s"
rm -f "$O/lib.a"; ar rcs "$O/lib.a" "$O"/*.o
l=$(mktemp -d); bad=0
for p in wireless slow sound units cable ours wired; do unshare -Urn bash -c 'ip link set lo up; exec bash "$@"' - "$me" $p > "$l/$p" 2>&1 & echo $! > "$l/$p.pid"; done
for p in wireless slow sound units cable ours wired; do
    if wait "$(cat "$l/$p.pid")"; then echo "== $p: OK ($(grep -c "^OK" "$l/$p") checks, $(tail -1 "$l/$p"))"; else echo "== $p: FAIL"; tail -${LINES_BAD:-70} "$l/$p"; bad=1; fi
done
rm -rf "$l"; [ $bad = 0 ] && echo "test_carplay_host: OK (${SECONDS} s)"; exit $bad
fi
I+=(-I"$o/include" -I"$f/include")
# -funsigned-char, and the alignment checks above: as on the unit (ARM); the cable parts come from the x86 NBT
S="-funsigned-char -fsanitize=address,undefined -fno-sanitize-recover=undefined -DCP_RAM=\"$t/ram-\" -DNIGHT_FILE=\"$t/ram-night\""
common="src/carplay/cp_airplay.c src/carplay/cp_audio.c src/carplay/cp_bplist.c src/carplay/cp_btaddr.c src/carplay/cp_codec.c src/carplay/cp_crypto.c
        src/carplay/cp_input.c src/carplay/cp_link.c src/carplay/cp_mic.c src/carplay/cp_net_posix.c src/carplay/cp_net_lwip.c src/carplay/cp_net_two.c src/carplay/cp_screen.c src/carplay/cp_util.c"
case $1 in wireless|slow|sound|cable|ours)
gcc $F $S -Wall -Wextra "${I[@]}" -o "$t/nbt-carplay" src/carplay/nbt_carplay_id4.c src/carplay/cp_iap2.c \
    src/carplay/cp_wired.c src/carplay/cp_usb.c src/carplay/cp_power.c src/carplay/cp_lockdown.c src/carplay/cp_ncm.c tests/carplay_fake_acp.c tests/carplay_fake_usb.c \
    $common "$O/lib.a" -lpthread -ldl -lm
g++ -std=gnu++0x -Wall -g -Isrc -Iinclude -o "$t/link" tests/carplay_link_host.cpp src/carplay_link.cpp -lpthread ;;
esac
case $1 in
wireless) python3 tests/test_carplay_wireless.py "$t/nbt-carplay" "$t/link" ;;
slow) python3 tests/test_carplay_slow.py "$t/nbt-carplay" "$t/link" ;;   # an iPhone that falls behind, or reads nothing
sound)   # --sound: CarPlay's own sound and calls
mkdir "$t/a2i"; gcc $F -shared -fPIC -Isrc/carplay -o "$t/a2i/liba2i_client.so" tests/fake_a2i.c -lm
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
gcc $F $S -Wall -Wextra "${I[@]}" -o "$t/annexb-test" src/carplay/test_annexb_host.c
part "$t/annexb-test"
gcc $F $S "${I[@]}" -o "$t/input-test" src/carplay/test_input_host.c -lpthread
part "$t/input-test"
gcc $F $S "${I[@]}" -I"$t" -o "$t/send-test" src/carplay/test_usb_send_host.c -lpthread
part "$t/send-test"
gcc $F "${I[@]}" -o "$t/hq-test" src/carplay/test_hq_resample_host.c -lpthread -lm
part "$t/hq-test"
;;
cable)
gcc $F $S "${I[@]}" -o "$t/ncm" src/carplay/test_ncm_host.c src/carplay/cp_ncm.c src/carplay/cp_net_lwip.c src/carplay/cp_net_posix.c \
    src/carplay/cp_net_two.c src/carplay/cp_util.c "$O/lib.a" -lpthread -lm
"$t/ncm" | tail -3
python3 tests/test_carplay_cable.py "$t/nbt-carplay" "$t/link" "$t/ram-" ;;
ours)   # wireless with everything of ours: the Bluetooth helper, main.cpp's CarPlay part, VideoManager and the decoder code
{ sed -n '/^static void onVideoFrame(/,/^}/p' src/main.cpp; sed -n '/^\/\/ ---- CarPlay on iDrive 4/,/^static void onUsbConnected/p' src/main.cpp | sed '$d'; } > "$t/carplay_main_part.inc"
[ "$(grep -c '^static .*onCarplay' "$t/carplay_main_part.inc")" = 5 ]
SAN="-fsanitize=address,undefined"
g++ -std=gnu++0x -Wall -g $SAN -DNBT_HOST_TEST -I"$t" -Itests -Itests/qnx_stub -Isrc -Iinclude -o "$t/main" tests/carplay_main_host.cpp src/carplay_link.cpp src/most/client.cpp tests/fake_dsi_client.cpp src/cluster/screen_nav.cpp \
    src/aa_session.cpp src/aa_cryptor.cpp src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp -lssl -lcrypto -lpthread -lm
mkdir "$t/ram"; H="-std=gnu++0x -Wall -DNBT_HOST_TEST -Isrc -Iinclude -DNBT_ID4_RAM=\"$t/ram\" -DNBT_ID4_DEV=\"$t/ram\""
g++ $H -o "$t/helper" tests/test_id4_bt.cpp src/id4_bt.cpp src/wireless_setup.cpp src/gcf_client.cpp -ldl -lpthread
g++ $H -shared -fPIC -o "$t/libsac.so" tests/fake_sac.cpp src/gcf_client.cpp -ldl -lpthread
echo | g++ -shared -fPIC -x c++ - -o "$t/libtools_common.so"
LD_LIBRARY_PATH=$t FAKE_LOG=$t/calls python3 tests/test_carplay_wireless.py "$t/nbt-carplay" "$t/main" "$t/helper" "$t/ram" ;;
wired)   # the wired program's own test: the parts it shares must still do the same
gcc $F $S "${I[@]}" -o "$t/airplay" src/carplay/test_airplay_host.c src/carplay/cp_vin.c $common "$O/lib.a" -lpthread -ldl -lm
mkdir "$t/audio"; mkfifo "$t/in"
"$t/airplay" "$t/state" "$t/dump" "$t/in" "$t/audio" > "$t/log" 2>&1 & p=$!
sleep 1
python3 tests/carplay_test.py "$t/dump" "$t/in" "$t/audio" || { tail -30 "$t/log"; kill $p; exit 1; }
kill $p; wait $p || true ;;
esac
echo "$1: OK (${SECONDS} s)"
