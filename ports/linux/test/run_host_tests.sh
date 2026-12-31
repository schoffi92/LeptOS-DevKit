#!/bin/sh
# run_host_tests.sh [PART...] - the program with real guests, on Linux or in
# WSL, after ./build.sh tests. Needs qemu-system-x86_64; no /dev/kvm: QEMU
# plays an AMD processor with SVM, and a Linux with KVM runs on that. Each
# part (parts.sh) has a QEMU of its own, side by side: about 90 s. With few
# processors give a few parts at a time.
HERE=$(cd "$(dirname "$0")" && pwd)
B=$HERE/../build; TB=$B/test
[ -x "$TB/linux" ] || { echo "run ./build.sh tests first" >&2; exit 2; }
W=$(mktemp -d); trap 'chmod -R u+rwx "$W"; rm -rf "${W:?}"' EXIT
[ $# -gt 0 ] || set -- disk nonsense first pipe keep shell big files files2 user net windows

part() {
    if [ "$1" = disk ]; then
        for s in 1 2 3 4; do ASAN_OPTIONS=detect_leaks=0 timeout 100 "$TB/disktest" "$W" $s & done
        wait; echo ALL-DONE; return
    fi
    if [ "$1" = nonsense ]; then
        for s in 1 2 3 4; do
            mkdir "$W/root$s"
            ASAN_OPTIONS=detect_leaks=0 timeout 100 "$TB/filestest" "$W/root$s" $s 30 || echo "FAIL: seed $s: $?" &
        done
        for s in 1 2; do for k in address thread; do
            ASAN_OPTIONS=detect_leaks=0 timeout 100 "$TB/netfuzz-$k" $s 30 || echo "FAIL: $k, seed $s: $?" &
            mkdir "$W/host$k$s"
            ASAN_OPTIONS=detect_leaks=0 timeout 100 "$TB/hosttest-$k" "$W/host$k$s" $s 30 || echo "FAIL: windows, $k, seed $s: $?" &
        done; done
        wait; echo ALL-DONE; return
    fi
    R=$W/$1; mkdir -p "$R/t"
    tar -xzf "$TB/alpine.tar.gz" -C "$R" --no-same-owner 2> /dev/null
    cp "$TB/linux" "$TB/ptyrun" "$TB/nettest" "$B"/share/linux/* "$R/t/"; chmod a+r "$R"/t/*
    cp "$HERE/inside.sh" "$R/t/"; cp "$HERE/outer.sh" "$R/init"; chmod 755 "$R/init"
    { cat "$HERE/parts.sh"; echo "part_$1"; } > "$R/t/part"
    (cd "$R" && find . | cpio -o -H newc -R 0:0 --quiet | gzip -1) > "$W/$1.gz"
    # Only "internet" (not run unless asked for) has a network.
    NET=none; [ "$1" != internet ] || NET=user,model=virtio-net-pci
    # QEMU 4.2's nested paging never gets a guest going: NPT=0 there (slower).
    timeout 170 qemu-system-x86_64 -cpu max -m 2300 -smp 2 -nographic -no-reboot -nic "$NET" -kernel "$TB/outer-kernel" \
        -initrd "$W/$1.gz" -append "console=ttyS0 quiet panic=1 rdinit=/init kvm_amd.npt=${NPT:-1}" < /dev/null
}
for p in "$@"; do part "$p" > "$W/$p.out" 2>&1 & done
wait
bad=0
for p in "$@"; do
    echo "---- $p"
    if grep -aq "FAIL" "$W/$p.out" || ! grep -aq "ALL-DONE" "$W/$p.out"; then bad=1; tail -c 5000 "$W/$p.out"
    else grep -a "PASS\|^idle" "$W/$p.out"; fi
done
[ $bad = 0 ] && echo "all passed"
exit $bad
