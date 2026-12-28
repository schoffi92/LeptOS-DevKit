#!/bin/sh
# build.sh - fd for LeptOS, as a pack (fd.lapp): /apps/fd/bin/fd once
# installed.
#
#   ./build.sh            fetch, patch, build: fd.lapp
#   ./build.sh clean      remove what it made
#
# Needs ports/rust built, and curl, git, gcc, patch, python3 and binutils: run
# it on Linux or in WSL. The pack is signed with $PACK_KEY (default
# ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
VERSION=10.5.2
URL=https://github.com/sharkdp/fd/archive/refs/tags/v$VERSION.tar.gz
SHA256=8991b6504cac33c00528050622dfe3f2a0db1be1a6faf99f69b46d1a8f737dc5
PROGRAM=fd
# Without jemalloc, which does not know LeptOS, and completions for other shells.
FEATURES="--no-default-features"
PROFILE=release
. "$HERE/../rust/port.sh"
port_main "$@"
