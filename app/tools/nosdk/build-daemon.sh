#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Builds the nbt-aad daemon from Git Bash with a Windows QNX SDP 6.5 that has no ARM target files (armle-v7).
#   CARLIBS=<folder with copies of the unit's own libraries> ./build-daemon.sh OUTPUT-FOLDER
# CARLIBS needs libc.so.3 libm.so.2 libsocket.so.3 libusbdi.so.2 libstdc++.so.6 from /lib (libc from the boot image), and
# liba2i_client.so libscreen.so.1 libssl.so.2 libcrypto.so.2.
# They are BMW/QNX files: take them from your own unit and keep them out of the repository.
set -e
: "${CARLIBS:?folder with the unit's libraries}" "${1:?output folder}"
Q=${QNX650:-C:/QNX650}
mkdir -p "$1/obj"
out=$(cygpath -m "$(cd "$1" && pwd)")
here=$(cygpath -m "$(cd "$(dirname "$0")" && pwd)")
root=$(cygpath -m "$(cd "$(dirname "$0")/../.." && pwd)")
cd "$root"
export QNX_HOST="$Q/host/win32/x86" QNX_TARGET="$Q/target/qnx6"
bin="$QNX_HOST/usr/bin/ntoarmv7"
gcc="$QNX_HOST/usr/lib/gcc/arm-unknown-nto-qnx6.5.0eabi/4.4.2"
cpu="-march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp"
flags="-O2 -Wall -D_QNX_SOURCE -D__LITTLEENDIAN__ $cpu -I./include -I./src -DNBT_CLUSTER_VIDEO"
assemble() { "$bin-as.exe" -EL $cpu -meabi=5 -o "$1" "$2"; }
objs=
for s in $(sed -n '/^SRCS = /,/^$/p;/^SRCS += /p' Makefile | tr -d '\\\r' | tr ' ' '\n' | grep '\.cpp$') \
         src/audio/speex.c tools/nosdk/popen.c; do
    o="$out/obj/$(echo "$s" | tr / _)"
    case $s in
        *.cpp) "$bin-g++.exe" -S $flags -std=gnu++0x -isystem "$QNX_TARGET/usr/include" -o "$o.s" "$s" ;;
        *) "$bin-gcc.exe" -S $flags -isystem "$QNX_TARGET/usr/include" -o "$o.s" "$s" ;;
    esac
    assemble "$o.o" "$o.s"
    objs="$objs $(echo "$s" | tr / _).o"
done
assemble "$out/obj/crt.o" "$here/crt.s"
python "$root/tools/dce_bench/libc_stub.py" "$CARLIBS/libc.so.3" > "$out/obj/libc_stub.s"
assemble "$out/obj/libc_stub.o" "$out/obj/libc_stub.s"
"$bin-ld.exe" -EL -shared -soname libc.so.3 -o "$out/obj/libc.so.3" "$out/obj/libc_stub.o"
cd "$out/obj"
MSYS_NO_PATHCONV=1 "$bin-ld.exe" -EL --eh-frame-hdr --no-undefined -dynamic-linker /usr/lib/ldqnx.so.2 \
    -rpath /opt/mm/lib:/lib:/usr/lib -rpath-link "$CARLIBS" -o "$out/nbt-aad" crt.o "$gcc/crtbegin.o" $objs \
    "$CARLIBS/liba2i_client.so" "$CARLIBS/libsocket.so.3" "$CARLIBS/libssl.so.2" "$CARLIBS/libcrypto.so.2" "$CARLIBS/libscreen.so.1" \
    "$CARLIBS/libusbdi.so.2" "$CARLIBS/libstdc++.so.6" "$CARLIBS/libm.so.2" "$out/obj/libc.so.3" "$gcc/libgcc.a" \
    "$gcc/crtend.o"
"$bin-readelf.exe" -l "$out/nbt-aad" | grep -q "interpreter: /usr/lib/ldqnx.so.2\]"
echo "built $out/nbt-aad"
