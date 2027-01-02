#!/bin/bash
# leptos-vm.sh - run something on LeptOS itself, in a VirtualBox VM that is
# rolled back to its snapshot first, so every run starts from the same system.
# For Git Bash on the Windows PC that VirtualBox runs on.
#
#   ports/leptos-vm.sh [option...] FILE... -- COMMAND
#
# The FILEs go to /tmp/t on LeptOS, where COMMAND (LeptOS's sh) runs; its exit
# status is this script's. Then the VM is switched off.
#
#   --root    COMMAND runs as root. sudo asks on LeptOS's own screen, and this
#             types $LEPTOS_VM_PASSWORD there
#   --keep    leave the VM running afterwards
#   --as-is   no rollback: go on with a VM that --keep left running
#
#   ports/leptos-vm.sh ports/fd/build/fd -- './fd --version'
#
# THE ROLLBACK THROWS AWAY everything put on the VM since the snapshot, whoever
# put it there. A VM that is running is taken to be in use, and left alone.
#
# The snapshot needs Dropbear at boot, port 22 open, and the key's public half
# in ~/.ssh/authorized_keys. From the environment:
VM=${LEPTOS_VM:-LeptOS Clone}
SNAPSHOT=${LEPTOS_VM_SNAPSHOT:-init}
PORT=${LEPTOS_VM_PORT:-2224}                    # of 127.0.0.1, forwarded to 22
KEY=${LEPTOS_VM_KEY:-$HOME/.ssh/leptos_test_vm}
LOGIN=${LEPTOS_VM_USER:-jack}@127.0.0.1
LIMIT=${LEPTOS_VM_LIMIT:-300}                   # seconds for COMMAND
VBOX=${VBOXMANAGE:-/c/Program Files/Oracle/VirtualBox/VBoxManage.exe}

die() { echo "leptos-vm.sh: $*" >&2; exit 125; }
root=0 keep=0 fresh=1 files=()
while [ $# -gt 0 ]; do
    case $1 in
    --root) root=1 ;;
    --keep) keep=1 ;;
    --as-is) fresh=0 ;;
    --) shift; break ;;
    -*) die "no option $1" ;;
    *) [ -f "$1" ] || die "no file $1"; files+=("$1") ;;
    esac
    shift
done
[ $# -gt 0 ] || die "no command: leptos-vm.sh [option...] FILE... -- COMMAND"
[ $root = 0 ] || [ -n "$LEPTOS_VM_PASSWORD" ] || die "--root needs LEPTOS_VM_PASSWORD"

vbox() {                # it is locked for a moment after each change
    local i out
    for i in 1 2 3 4 5 6 7 8; do
        out=$("$VBOX" "$@" 2>&1) && return
        sleep 1
    done
    die "VBoxManage $*: $out"
}
running() { "$VBOX" list runningvms | grep -qF "\"$VM\""; }
off() { ! running || vbox controlvm "$VM" poweroff; }
W=$(mktemp -d)
trap '[ $keep = 1 ] || off; rm -rf "${W:?}"' EXIT
O=(-i "$KEY" -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=3 -o LogLevel=ERROR
   -o StrictHostKeyChecking=accept-new -o UserKnownHostsFile="$HOME/.ssh/known_hosts_leptos_clone")
on() { ssh "${O[@]}" -p "$PORT" "$LOGIN" "$@"; }

if [ $fresh = 1 ]; then
    if running; then keep=1; die "$VM is running: switch it off, or use --as-is"; fi
    vbox snapshot "$VM" restore "$SNAPSHOT"
    vbox startvm "$VM" --type headless
fi
for i in $(seq 60); do on true 2>/dev/null && break; [ "$i" != 60 ] || die "$VM does not answer on port $PORT"; sleep 1; done

on 'rm -rf /tmp/t; mkdir /tmp/t' || die "no /tmp/t"
[ ${#files[@]} = 0 ] || scp -q -O "${O[@]}" -P "$PORT" "${files[@]}" "$LOGIN:/tmp/t/" || die "cannot copy"
printf 'cd /tmp/t\n%s\n' "$*" > "$W/command.sh"
printf 'sh /tmp/t/command.sh > /tmp/t/out 2>&1 < /dev/null\necho $? > /tmp/t/status.new\nmv /tmp/t/status.new /tmp/t/status\n' > "$W/root.sh"
scp -q -O "${O[@]}" -P "$PORT" "$W/command.sh" "$W/root.sh" "$LOGIN:/tmp/t/" || die "cannot copy"
on 'cd /tmp/t; rm -f status out; chmod 755 *'

if [ $root = 0 ]; then
    timeout "$LIMIT" ssh "${O[@]}" -p "$PORT" "$LOGIN" 'sh /tmp/t/command.sh'
    exit
fi
# The terminal has to stay as long as the command runs.
sleep "$LIMIT" | ssh -tt "${O[@]}" -p "$PORT" "$LOGIN" "sudo /bin/sh /tmp/t/root.sh; sleep $LIMIT" > "$W/tty" 2>&1 &
sleep 3
vbox controlvm "$VM" keyboardputstring "$LEPTOS_VM_PASSWORD"
vbox controlvm "$VM" keyboardputscancode 1c 9c
end=$((SECONDS + LIMIT)) status=
while [ -z "$status" ] && [ $SECONDS -lt $end ]; do sleep 2; status=$(on 'cat /tmp/t/status' 2>/dev/null); done
on 'cat /tmp/t/out'
[ -n "$status" ] || { cat "$W/tty" >&2; die "it did not end (or not start) in $LIMIT seconds"; }
exit "$status"
