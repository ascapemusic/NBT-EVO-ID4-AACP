#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Builds nbt-carplay (src/carplay, GPL-3.0-only, a program of its own) like build-daemon.sh.
#   CARLIBS=<the unit's own libraries> CPDEPS=<folder with mbedtls/, monocypher/ and lwip/> ./build-carplay.sh OUTPUT-FOLDER
# CPDEPS: Mbed TLS 3.6.7 (library/, include/; x509.c patched and AESNI, AESCE, PADLOCK, HAVE_ASM off) and Monocypher 4.0.2
# (src/), all made by prepare_carplay_deps.py; lwIP 2.2.1 (src/ with api/, core/, netif/, include/) for
# CarPlay by cable and over a USB Wi-Fi stick; opus/ 1.5.2 and faad2/ 2.11.2 for the wireless sound. Objects of Mbed TLS,
# Monocypher, Opus and FAAD2 are kept in OUTPUT-FOLDER.
set -e
: "${CARLIBS:?folder with the unit's libraries}" "${CPDEPS:?folder with mbedtls/, monocypher/ and lwip/}" "${1:?output folder}"
Q=${QNX650:-C:/QNX650}
mkdir -p "$1/obj"
out=$(cygpath -m "$(cd "$1" && pwd)")
deps=$(cygpath -m "$(cd "$CPDEPS" && pwd)")
here=$(cygpath -m "$(cd "$(dirname "$0")" && pwd)")
root=$(cygpath -m "$(cd "$(dirname "$0")/../.." && pwd)")
cd "$root"
export QNX_HOST="$Q/host/win32/x86" QNX_TARGET="$Q/target/qnx6"
bin="$QNX_HOST/usr/bin/ntoarmv7"
gcc="$QNX_HOST/usr/lib/gcc/arm-unknown-nto-qnx6.5.0eabi/4.4.2"
cpu="-march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp"
flags="-O2 -std=gnu99 -ffunction-sections -fdata-sections -D_QNX_SOURCE -D__LITTLEENDIAN__ $cpu -isystem $QNX_TARGET/usr/include"
one() { # SOURCE OBJECT FLAGS [INCLUDES, which may have spaces]   (Git Bash would make a Windows path of the chip's)
    s1=$1 o1=$2 f1=$3; shift 3
    MSYS2_ARG_CONV_EXCL=-DACP_NODE "$bin-gcc.exe" -S $flags $f1 "$@" -DACP_NODE='"/dev/i2c/i2c_1/acp"' -DMBEDTLS_PLATFORM_MS_TIME_ALT -DCP_NET_TWO \
        -I${LWOPTS:-src/carplay/lwip_port} -Isrc/carplay -Isrc/carplay/lwip_port -I"$deps/lwip/include" \
        -I"$deps/mbedtls/include" -I"$deps/mbedtls/library" -I"$deps/monocypher" -I"$deps/monocypher/optional" \
        -I"$deps/opus/include" -I"$deps/faad2/include" -o "$o1.s" "$s1" && "$bin-as.exe" -EL $cpu -meabi=5 -o "$o1" "$o1.s" && rm -f "$o1.s"
}
lib='-w -Wno-builtin-macro-redefined -D__FILE__="lib"'   # no path of this PC in the program
for s in "$deps"/mbedtls/library/*.c "$deps"/monocypher/*.c "$deps"/monocypher/optional/*.c; do
    case "$s" in */net_sockets.c|*/timing.c) continue ;; esac   # not for QNX, and not used
    o="$out/obj/lib_$(basename "$s" .c).o"
    [ -s "$o" ] || one "$s" "$o" "$lib"
done
lw="$deps/lwip"   # IPv6 only, see src/carplay/lwip_port/lwipopts.h
for s in "$lw"/api/api_lib.c "$lw"/api/api_msg.c "$lw"/api/err.c "$lw"/api/netbuf.c "$lw"/api/sockets.c "$lw"/api/tcpip.c \
    "$lw"/core/*.c "$lw"/core/ipv6/*.c "$lw"/netif/ethernet.c src/carplay/lwip_port/sys_arch.c; do
    one "$s" "$out/obj/lw_$(basename "$s" .c).o" "$lib"
done
# --stick: another lwIP with IPv4 (src/wifi/lwip_port/lwipopts.h) and its users, joined to one object that shows only its own
# names: the cable's lwIP has the same ones inside. -fno-common: a common variable would be one for both
rm -f "$out"/obj/st_*.o "$out"/obj/stick.o
st="$lib -fno-common -DCP_NET_STICK"
for s in "$lw"/api/api_lib.c "$lw"/api/api_msg.c "$lw"/api/err.c "$lw"/api/netbuf.c "$lw"/api/sockets.c "$lw"/api/tcpip.c \
    "$lw"/core/*.c "$lw"/core/ipv4/*.c "$lw"/core/ipv6/*.c "$lw"/netif/ethernet.c src/carplay/lwip_port/sys_arch.c; do
    LWOPTS=src/wifi/lwip_port one "$s" "$out/obj/st_$(basename "$s" .c).o" "$st"
done
for s in src/carplay/cp_net_lwip.c src/carplay/cp_wifi.c src/wifi/wifi_link.c src/wifi/wifi_relay_car.c; do
    LWOPTS=src/wifi/lwip_port one "$s" "$out/obj/st_$(basename "$s" .c).o" "-Wall -Wextra -fno-common -DCP_NET_STICK"
done
"$bin-ld.exe" -EL -r -o "$out/obj/stick.o" "$out"/obj/st_*.o
"$bin-objcopy.exe" -w --keep-global-symbol='stick_*' --keep-global-symbol='wifi_link_*' "$out/obj/stick.o"
op="$deps/opus" fa="$deps/faad2"   # CarPlay sends AAC-LC only: the other profiles and SBR stay out (LC_ONLY_DECODER, DISABLE_SBR)
grep -q "NBT: cut to the window" "$lw/core/tcp_in.c" || { echo "lwIP without our change: python prepare_carplay_deps.py --lwip $deps"; exit 1; }
for s in "$op"/celt/*.c "$op"/silk/*.c "$op"/silk/float/*.c "$op"/src/*.c; do
    case "$s" in */opus_custom_demo.c|*/opus_compare.c|*/opus_demo.c|*/repacketizer_demo.c) continue ;; esac
    o="$out/obj/op_$(basename "$s" .c).o"
    [ -s "$o" ] || one "$s" "$o" "$lib -DOPUS_BUILD -DUSE_ALLOCA -DHAVE_LRINTF -DHAVE_LRINT" "-I$op/celt" "-I$op/silk" "-I$op/silk/float"
done
for s in "$fa"/libfaad/*.c; do
    o="$out/obj/fa_$(basename "$s" .c).o"
    [ -s "$o" ] || one "$s" "$o" "$lib -DFIXED_POINT -DLC_ONLY_DECODER -DDISABLE_SBR -DHAVE_INTTYPES_H=1 -DHAVE_MEMCPY=1 -DHAVE_STRING_H=1 -DHAVE_STRINGS_H=1 -DHAVE_SYS_STAT_H=1 -DHAVE_SYS_TYPES_H=1 -DHAVE_LRINTF=1 -DPACKAGE_VERSION=\"2.11.2\"" "-I$fa/libfaad"
done
one tools/nosdk/popen.c "$out/obj/cp_popen.o" -w   # the unit's libc has none (cp_usb.c: pidin)
for s in src/carplay/nbt_carplay_id4.c src/carplay/cp_*.c; do
    case "$s" in */cp_wifi.c) continue ;; esac   # above
    one "$s" "$out/obj/cp_$(basename "$s" .c).o" "-Wall -Wextra"
done
"$bin-as.exe" -EL $cpu -meabi=5 -o "$out/obj/crt.o" "$here/crt.s"
python "$here/libc_stub.py" "$CARLIBS/libc.so.3" > "$out/obj/libc_stub.s"
"$bin-as.exe" -EL $cpu -meabi=5 -o "$out/obj/libc_stub.o" "$out/obj/libc_stub.s"
"$bin-ld.exe" -EL -shared -soname libc.so.3 -o "$out/obj/libc.so.3" "$out/obj/libc_stub.o"
cd "$out/obj"
MSYS_NO_PATHCONV=1 "$bin-ld.exe" -EL --gc-sections --no-undefined -dynamic-linker /usr/lib/ldqnx.so.2 -rpath /lib:/usr/lib \
    -rpath-link "$CARLIBS" -o "$out/nbt-carplay" crt.o "$gcc/crtbegin.o" cp_*.o stick.o lw_*.o lib_*.o op_*.o fa_*.o \
    "$CARLIBS/libusbdi.so.2" "$CARLIBS/libsocket.so.3" "$CARLIBS/libm.so.2" "$out/obj/libc.so.3" "$gcc/libgcc.a" "$gcc/crtend.o"
"$bin-readelf.exe" -l "$out/nbt-carplay" | grep -q "interpreter: /usr/lib/ldqnx.so.2\]"
grep -aq "/dev/i2c/i2c_1/acp" "$out/nbt-carplay"
if grep -aqE "[A-Z]:/[A-Za-z]" "$out/nbt-carplay"; then echo "a path of this PC is in nbt-carplay"; exit 1; fi
echo "built $out/nbt-carplay"
