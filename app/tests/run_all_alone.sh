#!/bin/bash
# run_all.sh with a /tmp and a network of its own: for when another copy of these tests runs on the same PC (they use fixed ports and files in /tmp).
#   wsl -e bash app/tests/run_all_alone.sh          (no root needed)
me=$(realpath "$(dirname "$0")/run_all.sh")
exec unshare -Urnm bash -c 'mount -t tmpfs tmpfs /tmp && ip link set lo up && ip link add d0 type dummy && ip addr add 10.9.9.9/24 dev d0 && ip link set d0 up && exec bash "$0"' "$me"
