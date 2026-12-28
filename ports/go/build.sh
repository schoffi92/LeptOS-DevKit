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
# Bootstrap: $GOROOT_BOOTSTRAP, else the go on PATH, else Go $VERSION for
# linux-amd64, fetched into bootstrap/ (Go 1.27 needs Go 1.24.6 or later).
# Needs curl, git and tar: run it on Linux or in WSL.
set -e

VERSION=1.27.5
HERE=$(cd "$(dirname "$0")" && pwd)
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
    curl -fsSL "https://go.dev/dl/go$VERSION.src.tar.gz" | tar -xz -C "$SRC" --strip-components=1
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

# ---- Bootstrap -------------------------------------------------------------
if [ -z "$GOROOT_BOOTSTRAP" ]; then
    if command -v go > /dev/null && [ "$(go env GOROOT)" != "$SRC" ]; then
        GOROOT_BOOTSTRAP=$(go env GOROOT)
    else
        if [ ! -x "$HERE/bootstrap/bin/go" ]; then
            mkdir -p "$HERE/bootstrap"
            curl -fsSL "https://go.dev/dl/go$VERSION.linux-amd64.tar.gz" \
                | tar -xz -C "$HERE/bootstrap" --strip-components=1
        fi
        GOROOT_BOOTSTRAP=$HERE/bootstrap
    fi
fi
export GOROOT_BOOTSTRAP

# ---- Build -----------------------------------------------------------------
cd "$SRC/src"
env -u GOROOT -u GOOS -u GOARCH -u GOFLAGS ./make.bash
# A first check: the standard library builds for LeptOS.
GOOS=leptos GOARCH=amd64 CGO_ENABLED=0 GOFLAGS= "$SRC/bin/go" build std
echo "build.sh: $HERE/leptos-go is go for LeptOS (GOOS=leptos GOARCH=amd64)"
