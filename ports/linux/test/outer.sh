#!/bin/sh
# outer.sh - runs in QEMU's Linux (it is /init there): the port's program and
# its guest. Prints PASS and FAIL lines, then switches the machine off.
export PATH=/bin:/sbin:/usr/bin:/usr/sbin HOME=/tmp/home TERM=xterm
mount -t proc p /proc; mount -t sysfs s /sys; mount -t devtmpfs d /dev; mkdir -p /dev/pts $HOME; mount -t devpts x /dev/pts
ip link set lo up
exec < /dev/null
L="/t/linux --files /t"
check() { if [ "$2" = "$3" ]; then echo "PASS: $1 ($(cut -d. -f1 /proc/uptime) s)"; else echo "FAIL: $1: [$2], not [$3]"; fi; }
ls -l /dev/kvm
eval "$(cat /t/part)"
echo ALL-DONE
poweroff -f
