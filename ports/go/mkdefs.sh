#!/bin/sh
# mkdefs.sh - regenerate package syscall's generated files for LeptOS from
# the devkit's headers.
#
#   mkdefs.sh GOROOT          $GOROOT/src/syscall/z*_leptos_amd64.go
#   mkdefs.sh --host GOROOT   $GOROOT/src/syscall/z*_leptoshost_amd64.go:
#                             the same from this machine's glibc, for the
#                             host test build (tag leptoshost, test/)
#
# GOROOT is a Go tree with this port applied; its bin/go runs cgo. The
# values come from the C library's headers through cgo -godefs, as on
# other systems from theirs.
set -e
host=0
[ "$1" = --host ] && { host=1; shift; }
HERE=$(cd "$(dirname "$0")" && pwd)
DK=${LEPTOS_DEVKIT:-$(cd "$HERE/../.." && pwd)}
GOROOT=$(cd "$1" && pwd)
GO=$GOROOT/bin/go
GOFMT=$GOROOT/bin/gofmt
if [ $host = 1 ]; then
    CFLAGS="-D_GNU_SOURCE"
    name=leptoshost tags="leptos \&\& leptoshost"
else
    GI=$(gcc -print-file-name=include)
    CFLAGS="-nostdinc -std=gnu11 -D__LeptOS__ -D_POSIX_TIMERS=200809L -D_POSIX_MONOTONIC_CLOCK=200809L
     -isystem $DK/include/leptos -isystem $DK/include -isystem $GI"
    name=leptos tags="leptos \&\& amd64 \&\& !leptoshost"
fi

S=$GOROOT/src/syscall
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# Types.
cp "$S/types_leptos.go" "$T/"
(cd "$T" && GOARCH=amd64 "$GO" tool cgo -godefs -- $CFLAGS types_leptos.go) |
    sed -e "s|^// cgo -godefs -- .* types_leptos.go\$|// cgo -godefs types_leptos.go (ports/go/mkdefs.sh)|" \
        -e "s|^package syscall\$|//go:build $tags\n\npackage syscall|" \
        -e 's/X__fds_bits/Bits/' >"$T/ztypes.go"
"$GOFMT" "$T/ztypes.go" >"$S/ztypes_${name}_amd64.go"

# Constants, errors and signals.
# (its first line names the command: without the folders of this machine)
python3 "$HERE/mkerrors.py" syscall "$GO" $CFLAGS |
    sed -e '1s| -isystem [^ ]*||g' -e '1s| *$||' >"$T/zerrors.go"
"$GOFMT" "$T/zerrors.go" >"$S/zerrors_${name}_amd64.go"

# The C library calls: mksyscall_libc.pl, as for Solaris, then libc.so.2.
# The same for both: the host's libc.so.2 is glibc under LeptOS's name.
if [ $host = 0 ]; then
    (cd "$S" && perl mksyscall_libc.pl -solaris -tags leptos,amd64 syscall_leptos.go syscall_leptos_amd64.go) |
        sed -e 's/"libc\.so"/"libc.so.2"/' \
            -e 's|^// mksyscall_libc.pl -solaris |// mksyscall_libc.pl -solaris (ports/go/mkdefs.sh) |' >"$T/zsyscall.go"
    "$GOFMT" "$T/zsyscall.go" >"$S/zsyscall_leptos_amd64.go"
fi

echo "mkdefs.sh: $S/z*_${name}_amd64.go"
