#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Builds nbt-wifi (src/wifi, GPL-3.0-only with GPL-2.0, BSD and ISC drivers, a program of its own) like build-carplay.sh.
#   CARLIBS=<the unit's own libraries> CPDEPS=<folder with mbedtls/ and lwip/> ./build-wifi.sh OUTPUT-FOLDER
# CPDEPS is the one of build-carplay.sh (prepare_carplay_deps.py). The drivers of one family (rtw88, rtw89, mt76) are linked
# into one object each, of which only the names of its *_glue.c for nbt_wifi.c can be seen from outside (rtw89_drv, mt76_drv,
# rtw88_nbt_*): each family has its own copy of the same stand-ins for Linux, with the same names (-fno-common: also of the
# variables). JOBS=N: compilers at a time (4). FAMILIES="rtw88 rtw89": without the others; their sticks are then refused in the log.
set -e
families=${FAMILIES:-rtw88 rtw89 mt76}   # rtw88 is always needed
: "${CARLIBS:?folder with the unit's libraries}" "${CPDEPS:?folder with mbedtls/ and lwip/}" "${1:?output folder}"
Q=${QNX650:-C:/QNX650}
mkdir -p "$1/obj-wifi"
out=$(cygpath -m "$(cd "$1" && pwd)")
deps=$(cygpath -m "$(cd "$CPDEPS" && pwd)")
here=$(cygpath -m "$(cd "$(dirname "$0")" && pwd)")
root=$(cygpath -m "$(cd "$(dirname "$0")/../.." && pwd)")
libs=$(cygpath -m "$(cd "$CARLIBS" && pwd)")
cd "$root"
grep -q "NBT: cut to the window" "$deps/lwip/core/tcp_in.c" || { echo "lwIP without our change: python prepare_carplay_deps.py --lwip $deps"; exit 1; }
export QNX_HOST="$Q/host/win32/x86" QNX_TARGET="$Q/target/qnx6"
bin="$QNX_HOST/usr/bin/ntoarmv7"
gcc="$QNX_HOST/usr/lib/gcc/arm-unknown-nto-qnx6.5.0eabi/4.4.2"
cpu="-march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp"
flags="-O2 -std=gnu99 -ffunction-sections -fdata-sections -D_QNX_SOURCE -D__LITTLEENDIAN__ $cpu -isystem $QNX_TARGET/usr/include"
o="$out/obj-wifi"
one() { # SOURCE OBJECT FLAGS [INCLUDES, which may have spaces]
    s1=$1 o1=$2 f1=$3; shift 3
    if "$bin-gcc.exe" -S $flags $f1 "$@" -o "$o1.s" "$s1" && "$bin-as.exe" -EL $cpu -meabi=5 -o "$o1" "$o1.s"; then rm -f "$o1.s"
    else echo "$s1" >> "$o/failed"; fi
}
n=0
par() { # as one, up to JOBS at a time
    one "$@" &
    n=$((n+1)); [ $((n % ${JOBS:-4})) -ne 0 ] || wait
}
rm -f "$o"/*.o "$o/failed"
F=src/wifi   # -fsigned-char: these were written for the NBT's x86, where char has a sign; on ARM it has none
lib='-w -Wno-builtin-macro-redefined -D__FILE__="lib"'   # no path of this PC in the program
linux="-funsigned-char -fno-strict-aliasing -fno-strict-overflow -fno-delete-null-pointer-checks"   # as Linux is built
for s in "$F"/*.c; do
    case "$s" in */test_*) continue ;; esac
    par "$s" "$o/nw_$(basename "$s" .c).o" "-Wall -Wextra -fsigned-char -DLWIP_IPV6=0" -I$F -I$F/lwip_port -Isrc/carplay/lwip_port -Isrc/carplay \
        -I"$deps/lwip/include" -I"$deps/mbedtls/include"
done
par $F/rtwn/rtwn_r21au.c "$o/nw_rtwn_r21au.o" "-Wall -fsigned-char" -I$F/rtwn
par $F/rtwn/rtwn_r88eu.c "$o/nw_rtwn_r88eu.o" "-Wall -fsigned-char -Wno-uninitialized" -I$F/rtwn -I$F   # FreeBSD's calibration fills its list in the first round
for d in $families; do
    for s in $F/$d/*.c; do
        w=$lib b=$(basename "$s" .c); case "$b" in *_glue) w=-Wall ;; esac
        par "$s" "$o/$d-$b.o" "$linux -fno-common $w" -I$F/$d "-I$F/$d/${b%%-*}" -I$F/$d/stub -I$F   # mt76: mt7921-mcu.c was mt7921/mcu.c
    done
done
lw="$deps/lwip"
for s in "$lw"/api/api_lib.c "$lw"/api/api_msg.c "$lw"/api/err.c "$lw"/api/netbuf.c "$lw"/api/sockets.c "$lw"/api/tcpip.c \
    "$lw"/core/*.c "$lw"/core/ipv4/*.c "$lw"/netif/ethernet.c src/carplay/lwip_port/sys_arch.c; do
    par "$s" "$o/lw_$(basename "$s" .c).o" "$lib -DLWIP_IPV6=0" -I$F/lwip_port -Isrc/carplay/lwip_port -I"$lw/include"
done
for s in aes aria asn1parse asn1write block_cipher camellia ccm cipher cipher_wrap chacha20 chachapoly cmac constant_time des gcm md md5 \
    nist_kw oid pkcs5 platform platform_util poly1305 ripemd160 sha1 sha256 sha3 sha512; do
    par "$deps/mbedtls/library/$s.c" "$o/tls_$s.o" "$lib -DMBEDTLS_PLATFORM_MS_TIME_ALT" -I"$deps/mbedtls/include" -I"$deps/mbedtls/library"
done
wait
if [ -f "$o/failed" ]; then echo "did not compile:"; cat "$o/failed"; exit 1; fi
for d in $families; do   # 1.6 MB of tables, but the stand-ins stay apart
    "$bin-ld.exe" -EL -r -o "$o/all-$d.o" "$o/$d"-*.o
    "$bin-nm.exe" -g --defined-only "$o/$d-${d}_glue.o" | tr -d '\r' | awk '{print $3}' | grep -E "^${d}_(drv|nbt_)" > "$o/keep-$d.txt"
    "$bin-objcopy.exe" --keep-global-symbols="$o/keep-$d.txt" "$o/all-$d.o" "$o/drv_$d.o"
    rm -f "$o/all-$d.o"
done
"$bin-as.exe" -EL $cpu -meabi=5 -o "$o/crt.o" "$here/crt.s"
python "$here/libc_stub.py" "$CARLIBS/libc.so.3" > "$o/libc_stub.s"
"$bin-as.exe" -EL $cpu -meabi=5 -o "$o/libc_stub.o" "$o/libc_stub.s"
"$bin-ld.exe" -EL -shared -soname libc.so.3 -o "$o/libc.so.3" "$o/libc_stub.o"
cd "$o"
MSYS_NO_PATHCONV=1 "$bin-ld.exe" -EL --gc-sections --no-undefined -dynamic-linker /usr/lib/ldqnx.so.2 -rpath /lib:/usr/lib \
    -rpath-link "$libs" -o "$out/nbt-wifi" crt.o "$gcc/crtbegin.o" nw_*.o drv_*.o lw_*.o tls_*.o \
    "$libs/libusbdi.so.2" "$libs/libsocket.so.3" "$libs/libm.so.2" "$o/libc.so.3" "$gcc/libgcc.a" "$gcc/crtend.o"
"$bin-strip.exe" "$out/nbt-wifi"
"$bin-readelf.exe" -l "$out/nbt-wifi" | grep -q "interpreter: /usr/lib/ldqnx.so.2\]"
if grep -aqE "[A-Z]:/[A-Za-z]" "$out/nbt-wifi"; then echo "a path of this PC is in nbt-wifi"; exit 1; fi
echo "built $out/nbt-wifi"
