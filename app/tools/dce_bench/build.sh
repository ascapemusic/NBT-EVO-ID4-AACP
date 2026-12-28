#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Builds dce_bench with the Windows QNX SDP 6.5 from Git Bash, also when its ARM target files are not installed.
#   CARLIBS=<folder with the unit's own libc.so.3, libdce.so.1, libmemmgr.so.1, libscreen.so.1> ./build.sh [OUTPUT]
# The libraries are BMW/QNX files: copy them from your own unit and keep them out of the repository.
# Assembler and linker are called by name: such an install's gcc looks for a plain "as" and does not find it.
set -e
: "${CARLIBS:?folder with libc.so.3, libdce.so.1, libmemmgr.so.1, libscreen.so.1}"
Q=${QNX650:-C:/QNX650}
out=${1:-$(pwd)/dce_bench}
cd "$(dirname "$0")"
export QNX_HOST="$Q/host/win32/x86" QNX_TARGET="$Q/target/qnx6"
bin="$QNX_HOST/usr/bin"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
t=$(cygpath -m "$tmp")
objs=
for s in crt_qnx_arm dce_bench; do
    "$bin/ntoarmv7-gcc.exe" -S -O2 -Wall -Wextra -std=gnu99 -I../../include -D_QNX_SOURCE -D__LITTLEENDIAN__ -march=armv7-a \
        -mfpu=vfpv3-d16 -mfloat-abi=softfp -isystem "$QNX_TARGET/usr/include" -o "$t/$s.s" "$s.c"
    "$bin/ntoarmv7-as.exe" -EL -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp -meabi=5 -o "$t/$s.o" "$t/$s.s"
    objs="$objs $t/$s.o"
done
python "$(cygpath -m "$PWD")/libc_stub.py" "$CARLIBS/libc.so.3" > "$tmp/libc_stub.s"
"$bin/ntoarmv7-as.exe" -EL -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp -meabi=5 -o "$t/libc_stub.o" "$t/libc_stub.s"
"$bin/ntoarmv7-ld.exe" -EL -shared -soname libc.so.3 -o "$t/libc.so.3" "$t/libc_stub.o"
# Git Bash would turn the loader's path into a Windows one.
MSYS_NO_PATHCONV=1 "$bin/ntoarmv7-ld.exe" -EL -dynamic-linker /usr/lib/ldqnx.so.2 --no-undefined -rpath-link "$t" -o "$out" $objs \
    "$CARLIBS/libdce.so.1" "$CARLIBS/libmemmgr.so.1" "$CARLIBS/libscreen.so.1" "$t/libc.so.3" \
    "$QNX_HOST/usr/lib/gcc/arm-unknown-nto-qnx6.5.0eabi/4.4.2/libgcc.a"
"$bin/ntoarmv7-readelf.exe" -l "$out" | grep -q "interpreter: /usr/lib/ldqnx.so.2\]"
