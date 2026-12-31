# parts.sh - what outer.sh runs, a function a part.
until_up() { while ! grep -q up /tmp/up 2>/dev/null; do sleep 1; done; }     # Linux has begun
part_first() {
    check "the first command" "$($L echo hello 2>/tmp/e)" hello; cat /tmp/e
    check "its kernel, and Alpine" "$($L sh -c 'uname -s -r; . /etc/os-release; echo $ID' | tr '\n' ' ')" "Linux 6.18.71-leptos alpine "
    $L sh -c 'exit 7'; check "the exit status" $? 7
    $L nosuchthing 2>/tmp/e; check "no such command" "$? $(cat /tmp/e)" "127 linux: nosuchthing: not found"
}
part_pipe() {
    check "from a pipe, to a pipe" "$(printf 'b\na\n' | $L sort | tr '\n' ' ')" "a b "
    check "output and errors apart" "$($L sh -c 'echo out; echo err >&2' 2>/dev/null)" out
    head -c 3000000 /dev/urandom > /tmp/r
    check "3 MB there and back" "$($L cat < /tmp/r | md5sum)" "$(md5sum < /tmp/r)"
    check "a reader that stops early" "$($L yes | head -2 | tr '\n' ' ')" "y y "
}
part_keep() {
    $L sh -c 'echo kept > /root/note; mkdir /opt/x; head -c 5000000 /dev/urandom > /opt/x/f; md5sum /opt/x/f > /opt/x/sum'
    check "files are kept" "$($L sh -c 'cat /root/note; md5sum -c /opt/x/sum')" "kept
/opt/x/f: OK"
    $L sh -c 'echo synced > /root/s; sync; echo up; sleep 100' > /tmp/up & c=$!; until_up; pkill -9 -f -- --host; wait $c; check "the host was killed: its window says so" $? 125
    check "killed after a sync: that is kept, the disk is whole" "$($L cat /root/s /root/note | tr '\n' ' ')" "synced kept "
    check "its clock" "$($L date +%Y)" "$(date +%Y)"
}
part_shell() {
    /t/ptyrun 101x37 $L > /tmp/o <<'S'
wait :~#
type stty size; tty\n
wait 37 101
wait /dev/pts/
wait :~#
size 60x20
type sleep 1; stty size\n
wait 20 60
type sleep 100\n
type \x03
wait :~#
type echo re""ady; cat\n
wait ready
type caf\xc3\xa9\n
wait caf
type \x04
type echo $TERM-$USER-$PWD\n
wait xterm-root-/root
type exit 3\n
end
S
    check "a shell: size, Ctrl+C, Ctrl+D, exit" $? 3; tail -c 900 /tmp/o
    /t/ptyrun 80x24 $L > /tmp/o <<'S'
wait :~#
type echo x > /root/gone; echo re""ady; sleep 200\n
wait ready
hup
S
    echo "ended: $?"
    check "the window closed: it ends in good order" "$($L cat /root/gone)" x
}
part_big() {
    check "many at once" "$($L sh -c 'for i in $(seq 200); do (echo $i) & done; wait; echo end' | sort -u | wc -l)" 201
    $L sh -c 'dd if=/dev/zero of=/big bs=1M count=100 2>/dev/null; rm /big; sync; fstrim / 2>&1; df / | tail -1'
    check "a file made and deleted gives its room back" "$([ $(du -m $HOME/.local/share/linux/disk | cut -f1) -lt 90 ] && echo yes)" yes; ls -ls $HOME/.local/share/linux/
    $L sh -c 'echo up; sleep 100' > /tmp/up & c=$!; until_up; sleep 3; h=$(pgrep -f -- --host)
    a=$(cut -d" " -f14,15 /proc/$h/stat); sleep 5; b=$(cut -d" " -f14,15 /proc/$h/stat)
    echo "idle: processor time (user system, 1/100 s) in 5 s: $a to $b"; kill $c; wait $c; check "ended by a signal" $? 143
    check "reset, while it runs" "$(echo yes | $L --reset 2>&1)" 'linux: Linux is running: "linux --stop" ends it'
    $L --stop; check "stopped" "$? $(pgrep -f -- --host)" "0 "
    echo no | $L --reset 2>/dev/null; check "reset, but no" $? 1
    echo yes | $L --reset 2>/dev/null; check "reset" "$? $(ls $HOME/.local/share/linux/disk 2>/dev/null)" "0 "
    check "-m" "$($L -m 100 sh -c 'free -m | sed -n 2p' 2>/dev/null | awk '{print ($2 > 60 && $2 < 100)}')" 1
}
part_files() {
    F=/tmp/share; mkdir -p $F/sub; echo leptos > $F/a; cd $F
    check "a file, by its path and in the same folder" "$($L sh -c 'pwd; cat a; cat /mnt/leptos/tmp/share/a' | tr '\n' ' ')" "/mnt/leptos/tmp/share leptos leptos "
    /t/linux --files /t sh /mnt/leptos/t/inside.sh 1 > /tmp/o 2>&1; cat /tmp/o
    check "all of it went through" "$(grep -c '^end of it' /tmp/o)" 1
    check "what Linux wrote is there" "$(md5sum < $F/big) $(cat $F/new) $(ls $F/many | wc -l)" "$(cat $F/big.sum | cut -d' ' -f1)  - from linux 300"
    check "links, as LeptOS sees them" "$(readlink $F/abs) $(readlink $F/rel)" "/tmp/share/a a"
    check "nothing hidden is left" "$(find $F -name '.linux*' | wc -l)" 0
    check "modes" "$(stat -c %a $F/new)" 640
}
part_files2() {
    F=/tmp/share; mkdir -p $F; echo leptos > $F/a
    $L sh /mnt/leptos/t/inside.sh 2 > /tmp/o 2>&1; cat /tmp/o
    check "all of it went through" "$(grep -c '^end of it' /tmp/o)" 1
    check "as LeptOS sees it" "$(stat -c %a $F/ro) $(date -r $F/big2 +%Y) $(cat $F/ro)" "444 2020 ro"
}
part_user() {       # a user who may not do everything
    F=/tmp/share; mkdir -p $F; echo leptos > $F/a; echo x > $F/new
    adduser -D -H -u 1000 bob; mkdir -p /tmp/bob; chown bob /tmp/bob; chmod 666 /dev/kvm; chmod 600 $F/a; echo mine > /tmp/bob/f; chown bob /tmp/bob/f
    su bob -s /bin/sh -c 'cd /tmp/bob; HOME=/tmp/bob /t/linux --files /t sh -c "
        cat f; stat -c %U f; stat -c %U /mnt/leptos/tmp/share/a
        cat /mnt/leptos/tmp/share/a; echo x > /mnt/leptos/etc/x; rm /mnt/leptos/tmp/share/new; chmod 777 /mnt/leptos/etc/passwd
        exec 2>&1; D=/mnt/leptos/tmp/bob/.local/share/linux/disk; cat \$D | wc -c; rm -f \$D; sh -c \": > \$D\"; echo end"' > /tmp/o 2>&1; cat /tmp/o
    check "only the rights of the user" "$(grep -c 'Permission denied\|not permitted' /tmp/o) $(head -4 /tmp/o | tail -3 | tr '\n' ' ') $(ls -d $F/new /etc/x 2>/dev/null)" "4 mine root nobody  $F/new"
    check "its own disk is safe from it" "$(grep -c 'busy' /tmp/o) $(tail -1 /tmp/o) $(su bob -s /bin/sh -c 'HOME=/tmp/bob /t/linux --files /t echo still' 2>&1)" "3 end still"
}
part_net() {        # the world: 192.0.2.1, with nettest's servers
    ip link add dummy0 type dummy; ip addr add 192.0.2.1/24 dev dummy0; ip link set dummy0 up; ip link set lo up
    ip route add default dev dummy0; echo "nameserver 192.0.2.1" > /etc/resolv.conf; echo "0 0" > /proc/sys/net/ipv4/ping_group_range
    /t/nettest serve & sleep 1; cd /t
    $L ./nettest client 2>&1 | tee /tmp/o
    check "all of it went through" "$(grep -c '^end of it' /tmp/o)" 1
    check "ping" "$($L sh -c 'ping -c 2 -s 1000 192.0.2.1 | grep -c "bytes from"; ping -c 1 100.115.92.1 | grep -c "bytes from"' | tr '\n' ' ')" "2 1 "
}
part_internet() {   # the real one: run_host_tests.sh internet
    ip link set lo up; ip addr add 10.0.2.15/24 dev eth0; ip link set eth0 up; ip route add default via 10.0.2.2; echo "nameserver 10.0.2.3" > /etc/resolv.conf
    $L sh -c 'time apk add git && git --version && time wget -O /tmp/k https://dl-cdn.alpinelinux.org/alpine/v3.25/releases/x86_64/alpine-minirootfs-3.25.1-x86_64.tar.gz && sha256sum /tmp/k' > /tmp/o 2>&1; tail -25 /tmp/o
    check "apk add, git, https" "$(grep -c "git version\|^b1382140c8e6c1b83d2aa7a1e2f1ea96d049110e9e75f79ea64af63ec0fa5a53" /tmp/o)" 2
}
part_windows() {
    D=$HOME/.local/share/linux
    # Three at the same moment, and none runs yet: one Linux for all.
    for i in 1 2 3; do $L sh -c "echo $i; cat /proc/sys/kernel/random/boot_id >> /root/ids" > /tmp/w$i 2>/tmp/e$i & done; wait
    cat /tmp/e?; check "three at once" "$(cat /tmp/w1 /tmp/w2 /tmp/w3 | tr '\n' ' ')" "1 2 3 "
    check "one Linux for all" "$($L sh -c 'sort -u /root/ids | wc -l')" 1
    check "the secret is the user's own" "$(stat -c %a $D/run $D | tr '\n' ' ')" "600 700 "
    s=$(date +%s); for i in 1 2 3 4 5 6 7 8 9 10; do $L true; done; check "ten more are quick" "$([ $(($(date +%s) - s)) -lt 10 ] && echo yes)" yes
    port=$(cut -d" " -f1 $D/run)
    check "without the secret nobody gets in" "$( (printf LINUXWIN; head -c 64 /dev/zero; sleep 2) | nc 127.0.0.1 $port | wc -c)" 0
    $L sh -c 'echo up; sleep 60; echo late' > /tmp/up & c=$!; until_up
    cat > /tmp/script <<'S'
wait :~#
type echo $((6*7))x\n
wait 42x
type sleep 77\n
hup
S
    /t/ptyrun 80x24 $L < /tmp/script > /dev/null; sleep 1
    check "a closed window's programs end, the others' stay" "$($L sh -c 'ps | grep -c "[s]leep 77"; ps | grep -c "[s]leep 60"' | tr '\n' ' ')" "0 2 "
    $L yes > /tmp/flood & y=$!; sleep 2; kill -9 $y; sleep 1
    check "a window killed in a flood" "$($L sh -c 'ps | grep -c "[y]es"')" 0
    s=$(date +%s); for i in $(seq 14); do $L sh -c "sleep 1; echo $i" > /tmp/m$i & done
    while [ $(cat /tmp/m? /tmp/m?? | wc -l) -lt 14 ] && [ $(($(date +%s) - s)) -lt 60 ]; do sleep 1; done
    check "more than ten: they wait" "$(cat /tmp/m? /tmp/m?? | sort -un | wc -l)" 14
    kill $c; wait $c
    sleep 22; check "after the last window it ends" "$(pgrep -f -- --host) $(ls $D | tr '\n' ' ')" " disk lock log "
    check "and starts again" "$($L sh -c 'sort -u /root/ids | wc -l')" 1
}
