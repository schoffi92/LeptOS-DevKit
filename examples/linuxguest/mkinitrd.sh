#!/bin/sh
# mkinitrd.sh BUSYBOX OUT: a first file system for the guest, on a Linux
# machine: a static busybox (Debian, Ubuntu: apt install busybox-static)
# and an init that starts its shell on the serial console.
set -e
[ $# = 2 ] || { echo "usage: mkinitrd.sh /path/to/static/busybox initrd.gz" >&2; exit 2; }
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
mkdir "$D/bin" "$D/dev" "$D/proc" "$D/sys" "$D/tmp"
cp "$1" "$D/bin/busybox"; chmod 755 "$D/bin/busybox"
cat > "$D/init" <<'I'
#!/bin/busybox sh
export PATH=/bin HOME=/ TERM=vt100
/bin/busybox --install -s /bin
mount -t devtmpfs dev /dev; mount -t proc proc /proc; mount -t sysfs sys /sys
exec < /dev/ttyS0 > /dev/ttyS0 2>&1
echo "Linux $(uname -r) as a guest of LeptOS; exit ends it"
setsid cttyhack sh
reboot -f
I
chmod 755 "$D/init"
(cd "$D" && find . | cpio -o -H newc --quiet) | gzip -9 > "$2"
