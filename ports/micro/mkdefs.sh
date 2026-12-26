#!/bin/sh
# mkdefs.sh - regenerate the generated files of LeptOS's golang.org/x/sys/unix
# (files/vendor/golang.org/x/sys/unix/z*.go) from the devkit's headers, and from
# this machine's glibc for the host test build (tag leptoshost).
#
#   mkdefs.sh GOROOT          (a Go tree with ports/go applied: its go runs cgo)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
DK=${LEPTOS_DEVKIT:-$(cd "$HERE/../.." && pwd)}
GO=$(cd "$1" && pwd)/bin/go
GOFMT=$(cd "$1" && pwd)/bin/gofmt
U=$HERE/files/vendor/golang.org/x/sys/unix
GI=$(gcc -print-file-name=include)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cp "$U/types_leptos.go" "$T/"

gen() { # name build-constraint cflags...
    name=$1 tags=$2; shift 2
    (cd "$T" && GOARCH=amd64 "$GO" tool cgo -godefs -- "$@" types_leptos.go) |
        sed -e "s|^// cgo -godefs -- .* types_leptos.go\$|// cgo -godefs types_leptos.go (ports/micro/mkdefs.sh)|" \
            -e "s|^package unix\$|//go:build $tags\n\npackage unix|" >"$T/z.go"
    "$GOFMT" "$T/z.go" >"$U/ztypes_${name}_amd64.go"
}
gen leptos "leptos \&\& amd64 \&\& !leptoshost" -nostdinc -std=gnu11 -D__LeptOS__ \
    -isystem "$DK/include/leptos" -isystem "$DK/include" -isystem "$GI"
gen leptoshost "leptos \&\& leptoshost" -D_GNU_SOURCE
echo "mkdefs.sh: $U/ztypes_leptos*_amd64.go"
