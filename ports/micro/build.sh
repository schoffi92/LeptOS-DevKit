#!/bin/sh
# build.sh - micro for LeptOS, as a pack (micro.lapp): the micro text editor,
# a Go program, built with ports/go (GOOS=leptos). Its syntax files, colour
# schemes, help and Lua plugins are inside the binary. Run as
# /apps/micro/bin/micro once the pack is installed, or from the desktop
# (it opens a Terminal).
#
#   ./build.sh            fetch, vendor, patch, build: micro.lapp
#   ./build.sh clean      remove what it made
#
# Built with ports/go (built first if it is not there). Fetches micro and
# its modules (go mod vendor) from the network. Needs curl, git and tar:
# run it on Linux or in WSL. The pack is signed with $PACK_KEY (default
# ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
set -e

VERSION=2.0.15
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
GOPORT=$DK/ports/go
GO=$GOPORT/upstream/bin/go
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
MODE=$1

if [ "$MODE" = clean ]; then
    rm -rf "$SRC" "$HERE/micro.lapp" "$HERE/pack"
    exit 0
fi

# ---- Go for LeptOS ---------------------------------------------------------
use_port go ports/go/upstream/bin/go
unset GOOS GOARCH GOFLAGS
export GOTOOLCHAIN=local GOFLAGS=-modcacherw

# ---- Source, and its modules in vendor/ --------------------------------------
if [ ! -d "$SRC/.git" ]; then
    rm -rf "$SRC"
    mkdir -p "$SRC"
    fetch_tar "https://github.com/zyedidia/micro/archive/refs/tags/v$VERSION.tar.gz" \
        612c775321c268c8f9e1767505ff378bca9b9ab66f5c41b69ecb2464ecf15084 "$SRC" --strip-components=1
    (cd "$SRC" && "$GO" mod vendor)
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
# The new files: golang.org/x/sys/unix, creack/pty and tcell for LeptOS.
cp -r "$HERE/files/." "$SRC/"

# ---- Build -------------------------------------------------------------------
# The syntax files' headers, as micro's Makefile makes them (on this machine).
"$GO" generate ./runtime
V=github.com/zyedidia/micro/v2/internal/util
GOOS=leptos GOARCH=amd64 CGO_ENABLED=0 "$GO" build -mod=vendor -trimpath \
    -ldflags "-s -w -X $V.Version=$VERSION -X $V.CommitHash=leptos -X '$V.CompileDate=$(date -u '+%B %d, %Y')'" \
    -o "$SRC/micro" ./cmd/micro

# ---- micro.lapp --------------------------------------------------------------
cd "$HERE"
set -- bin/micro="$SRC/micro" share/doc/micro/LICENSE="$SRC/LICENSE" \
    share/doc/micro/LICENSE-THIRD-PARTY="$SRC/LICENSE-THIRD-PARTY"
# The manifest lists every file: check it lists these.
for a in "$@"; do
    grep -q "\"path\": \"${a%%=*}\"" manifest.json || {
        echo "build.sh: manifest.json does not list ${a%%=*}" >&2; exit 1; }
done
if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
PACK_KEY=$KEY "$DK/bin/mkpack" micro.lapp manifest.json "$@"
if [ -n "$KEY" ]; then
    echo "micro.lapp: signed with $KEY"
else
    echo "micro.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
fi
