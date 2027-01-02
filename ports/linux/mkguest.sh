#!/bin/sh
# mkguest.sh ALPINE.tar.gz INIT OUT: what goes into the pack beside the
# kernel: OUT/initrd.gz with INIT, OUT/disk.gz with Alpine on ext4.
# build.sh calls it. Files must be root's, so it runs itself again in a
# user namespace, where it is root (unshare -r).
set -e
PATH=$PATH:/usr/sbin:/sbin       # mke2fs: not on every user's PATH
[ "$(id -u)" = 0 ] || exec unshare -r sh "$0" "$@"
HERE=$(cd "$(dirname "$0")" && pwd)
ALPINE=$1 INIT=$2 OUT=$3
D=$(mktemp -d); trap 'rm -rf "${D:?}"' EXIT
mkdir -p "$OUT" "$D/i" "$D/root"

cp "$INIT" "$D/i/init"; chmod 755 "$D/i/init"
mkdir "$D/i/dev"; touch -d @0 "$D/i/init" "$D/i/dev"
(cd "$D/i" && printf 'dev\ninit\n' | cpio -o -H newc --quiet --reproducible) | gzip -9n > "$OUT/initrd.gz"

tar -xzf "$ALPINE" -C "$D/root" --no-same-owner
R=$D/root
echo linux > "$R/etc/hostname"
printf '127.0.0.1\tlocalhost linux\n::1\tlocalhost\n' > "$R/etc/hosts"
echo "nameserver 100.115.92.1" > "$R/etc/resolv.conf"
echo "/dev/vda / ext4 rw,noatime,discard 0 0" > "$R/etc/fstab"
cat > "$R/etc/motd" <<'M'
Linux on LeptOS (Alpine). "apk add NAME" installs programs, "exit" leaves.
M
cat > "$R/etc/profile.d/leptos.sh" <<'M'
[ -f ~/.hushlogin ] || ! [ -t 1 ] || cat /etc/motd
M
rm -rf "$D/disk"; truncate -s 32G "$D/disk"
# (Tables written out here as zeros take no room; Linux would write them later.)
mke2fs -q -t ext4 -d "$R" -L linux -m 1 -J size=16 -E lazy_itable_init=0,lazy_journal_init=0 "$D/disk"
debugfs -w -R "set_inode_field /etc/shadow gid 42" "$D/disk" 2> /dev/null
python3 -I "$HERE/mkdisk.py" "$D/disk" "$OUT/disk.gz"
