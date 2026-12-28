#!/bin/sh
# build.sh - bat for LeptOS, as a pack (bat.lapp): /apps/bat/bin/bat once
# installed.
#
#   ./build.sh            fetch, patch, build: bat.lapp
#   ./build.sh clean      remove what it made
#
# Needs ports/rust built, and curl, git, gcc, patch, python3 and binutils: run
# it on Linux or in WSL. The pack is signed with $PACK_KEY (default
# ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
VERSION=0.27.0
URL=https://github.com/sharkdp/bat/archive/refs/tags/v$VERSION.tar.gz
SHA256=e7da57c30a7bf3c731bbc95d0be29ef14bab9e26ef8f0871df8ccaee241678dc
PROGRAM=bat
# Without the marks for what git has not seen yet: LeptOS has no git.
FEATURES="--no-default-features --features application"
PROFILE=release
. "$HERE/../rust/port.sh"
port_main "$@"
