# parts.sh - what outer.sh runs, a function a part.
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
    $L sh -c 'echo synced > /root/s; sync; sleep 100' & sleep 25; kill -9 $!; wait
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
type cat\n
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
    $L sleep 100 & sleep 18; check "a second one is refused" "$($L true 2>&1)" "linux: Linux is already running in another window"
    a=$(cut -d" " -f14,15 /proc/$!/stat); sleep 5; b=$(cut -d" " -f14,15 /proc/$!/stat)
    echo "idle: processor time (user system, 1/100 s) in 5 s: $a to $b"; kill $!; wait $!; check "ended by a signal" $? 143
    echo no | $L --reset 2>/dev/null; check "reset, but no" $? 1
    echo yes | $L --reset 2>/dev/null; check "reset" "$? $(ls $HOME/.local/share/linux)" "0 "
    check "-m" "$($L -m 100 sh -c 'free -m | sed -n 2p' 2>/dev/null | awk '{print ($2 > 60 && $2 < 100)}')" 1
}
