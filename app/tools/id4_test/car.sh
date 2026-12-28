#!/bin/bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# PC side of a parked iDrive 4 test, over an SSH connection that is already logged in (an OpenSSH control socket).
#   SOCK=<control socket> HOST=root@<unit> ./car.sh put <nbt-aad> | start usb|wlan|bt [NBT_X=..] | probe | log [file] | btlog | stop | restore | status | clean
set -e
: "${SOCK:?control socket}" "${HOST:?root@address}"
R=/net/hu-omap/dev/shmem
here=$(cd "$(dirname "$0")" && pwd)
car() { timeout "${T:-200}" ssh -S "$SOCK" -O proxy -o BatchMode=yes "$HOST" "$1"; }
put() { car "cat > $R/$2" < "$1"; car "cat $R/$2" < /dev/null | cmp - "$1" && echo "copied and compared: $2"; }
case "$1" in
put)
    put "${2:?the nbt-aad program}" nbt-aad-id4
    put "$here/aa.sh" aa.sh
    car "on -f /net/hu-omap chmod 755 /dev/shmem/nbt-aad-id4 /dev/shmem/aa.sh" < /dev/null ;;
log) if [ -n "$2" ]; then car "cat $R/nbt-aad.log" < /dev/null > "$2"; else car "cat $R/nbt-aad.log" < /dev/null; fi ;;
start|stop|status|clean|probe|restore|btlog)
    for a in "$@"; do case $a in *[!A-Za-z0-9_=.:-]*) echo "not allowed: $a"; exit 2 ;; esac; done
    car "on -f /net/hu-omap /bin/sh /dev/shmem/aa.sh $*" < /dev/null ;;
*) sed -n '4,6p' "$0"; exit 2 ;;
esac
