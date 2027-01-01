#!/bin/sh
# build.sh - Go for LeptOS: Go 1.27.5 with GOOS=leptos (amd64) added, as a
# toolchain on this machine that cross-compiles for LeptOS. Programs are
# built with ./leptos-go (go with GOOS=leptos GOARCH=amd64), and link
# dynamically with LeptOS's libc.so.2 through /lib/ld.so: no cgo, no
# devkit compiler needed.
#
#   ./build.sh            fetch, patch, make.bash: upstream/bin/go
#   ./build.sh clean      remove what it made
#
# Bootstrap: $GOROOT_BOOTSTRAP, else the go on PATH if it will do, else Go $VERSION for
# linux-amd64, fetched into bootstrap/ (Go 1.27 needs Go 1.24.6 or later).
# Needs curl, git and tar: run it on Linux or in WSL.
set -e

VERSION=1.27.5
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
MODE=$1

if [ "$MODE" = clean ]; then
    chmod -R u+w "$SRC" "$HERE/bootstrap" 2>/dev/null || true
    rm -rf "$SRC" "$HERE/bootstrap"
    exit 0
fi

# ---- Source ----------------------------------------------------------------
if [ ! -d "$SRC/.git" ]; then
    rm -rf "$SRC"
    mkdir -p "$SRC"
    fetch_tar "https://go.dev/dl/go$VERSION.src.tar.gz" \
        72b8bac669666b1a72706f0703babf8936f316183afd4cdc479adb2a59b34779 "$SRC" --strip-components=1
    git -C "$SRC" init -q
    git -C "$SRC" config core.autocrlf false
    git -C "$SRC" add -A
    git -C "$SRC" -c user.name=build -c user.email=build@localhost commit -q -m pristine
fi
cd "$SRC"
if git apply --check "$HERE/leptos.patch" 2>/dev/null; then
    git apply "$HERE/leptos.patch"
elif ! git apply --reverse --check "$HERE/leptos.patch" 2>/dev/null; then
    echo "build.sh: leptos.patch applies neither way to $SRC: is it $VERSION?" >&2
    exit 1
fi                                      # (else: already applied)
# The new files: the runtime, syscall and the rest for GOOS=leptos.
cp -r "$HERE/files/src/." "$SRC/src/"
# On a Windows drive git keeps no x bits, and make.bash runs these.
find "$SRC/src" "$SRC/misc" "$SRC/lib" -name '*.bash' -exec chmod +x {} + 2>/dev/null || true

# ---- Bootstrap -------------------------------------------------------------
if [ -z "$GOROOT_BOOTSTRAP" ]; then
    # (this machine's, if it is new enough: 1.24.6)
    v=$(GOTOOLCHAIN=local go env GOVERSION 2>/dev/null | sed -n 's/^go\([0-9.]*\).*/\1/p')
    if [ -n "$v" ] && [ "$(printf '1.24.6\n%s\n' "$v" | sort -V | head -1)" = 1.24.6 ] \
            && [ "$(go env GOROOT)" != "$SRC" ]; then
        GOROOT_BOOTSTRAP=$(go env GOROOT)
    else
        if [ ! -x "$HERE/bootstrap/bin/go" ]; then
            mkdir -p "$HERE/bootstrap"
            fetch_tar "https://go.dev/dl/go$VERSION.linux-amd64.tar.gz" \
                174b28eaedab04ef98bf14ee72d24122d14f66fcde618c76028b61d9f88fff91 "$HERE/bootstrap" --strip-components=1
        fi
        GOROOT_BOOTSTRAP=$HERE/bootstrap
    fi
fi
export GOROOT_BOOTSTRAP

# ---- Build -----------------------------------------------------------------
cd "$SRC/src"
env -u GOROOT -u GOOS -u GOARCH -u GOFLAGS bash make.bash
# The C library's types and constants, from this devkit's headers: a new
# LeptOS may have changed them since files/ was made. (syscall is compiled
# with each program, so Go itself need not be built again.)
if [ -f "$DK/include/leptos/sys/stat.h" ] && command -v gcc perl python3 > /dev/null; then
    sh "$HERE/mkdefs.sh" "$SRC"
    for f in "$SRC"/src/syscall/z*_leptos_amd64.go; do
        cmp -s "$f" "$HERE/files/src/syscall/${f##*/}" ||
            echo "build.sh: ${f##*/} differs from files/: this LeptOS has other types or constants; copy it there"
    done
fi
# A first check: the standard library builds for LeptOS.
GOOS=leptos GOARCH=amd64 CGO_ENABLED=0 GOFLAGS= "$SRC/bin/go" build std
port_made go
echo "build.sh: $HERE/leptos-go is go for LeptOS (GOOS=leptos GOARCH=amd64)"
