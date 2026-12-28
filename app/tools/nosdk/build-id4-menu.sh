#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Builds iDrive 4's "Android Auto" menu row (rhmiapp_id4/) from Git Bash with a Windows QNX SDP 6.5, like build-daemon.sh.
#   CARLIBS=<folder with copies of the unit's own libraries> ./build-id4-menu.sh OUTPUT-FOLDER
# CARLIBS needs libc.so.3 libsocket.so.3 libstdc++.so.6 from /lib and libAppFramework.A.so libCoreFramework.A.so from
# /opt/hmi/ID4/lib. They are BMW/QNX files: take them from your own unit and keep them out of the repository.
# OUTPUT-FOLDER/NbtAad4 and OUTPUT-FOLDER/NbtCarPlay4 (the CarPlay row) then hold the plug-in folders to copy to the
# unit (tools/id4_test/menu.sh).
set -e
: "${CARLIBS:?folder with the unit's libraries}" "${1:?output folder}"
Q=${QNX650:-C:/QNX650}
mkdir -p "$1/obj" "$1/NbtAad4" "$1/NbtCarPlay4"
out=$(cygpath -m "$(cd "$1" && pwd)")
root=$(cygpath -m "$(cd "$(dirname "$0")/../.." && pwd)")
cd "$root"
export QNX_HOST="$Q/host/win32/x86" QNX_TARGET="$Q/target/qnx6"
bin="$QNX_HOST/usr/bin/ntoarmv7"
cpu="-march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp"
python "$root/tools/dce_bench/libc_stub.py" "$CARLIBS/libc.so.3" > "$out/obj/libc_stub.s"
"$bin-as.exe" -EL $cpu -meabi=5 -o "$out/obj/libc_stub.o" "$out/obj/libc_stub.s"
"$bin-ld.exe" -EL -shared -soname libc.so.3 -o "$out/obj/libc.so.3" "$out/obj/libc_stub.o"
for n in NbtAad4 NbtCarPlay4; do
def=; [ $n = NbtCarPlay4 ] && def=-DNBT_ID4_CARPLAY
"$bin-g++.exe" -S -O2 -Wall -fPIC -D_QNX_SOURCE -D__LITTLEENDIAN__ $def $cpu -isystem "$QNX_TARGET/usr/include" \
    -o "$out/obj/$n.s" rhmiapp_id4/nbt_aad4_app.cpp
"$bin-as.exe" -EL $cpu -meabi=5 -o "$out/obj/$n.o" "$out/obj/$n.s"
cd "$out/obj"
MSYS_NO_PATHCONV=1 "$bin-ld.exe" -EL -shared --eh-frame-hdr -soname lib$n.so -rpath-link "$CARLIBS" \
    -o "$out/$n/lib$n.so" $n.o "$CARLIBS/libAppFramework.A.so" "$CARLIBS/libCoreFramework.A.so" \
    "$CARLIBS/libsocket.so.3" "$CARLIBS/libstdc++.so.6" "$out/obj/libc.so.3" \
    "$QNX_HOST/usr/lib/gcc/arm-unknown-nto-qnx6.5.0eabi/4.4.2/libgcc.a"
cd "$root"
done
cp rhmiapp_id4/NbtAad4.manifest rhmiapp_id4/NbtAad4.xml "$out/NbtAad4/"
python rhmiapp_id4/make_db.py "$out/NbtAad4"
python rhmiapp_id4/make_db.py "$out/NbtCarPlay4" carplay
echo "built $out/NbtAad4 and $out/NbtCarPlay4"
