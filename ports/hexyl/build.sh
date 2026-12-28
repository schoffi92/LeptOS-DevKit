#!/bin/sh
# build.sh - hexyl for LeptOS, as a pack (hexyl.lapp): /apps/hexyl/bin/hexyl once
# installed.
#
#   ./build.sh            fetch, patch, build: hexyl.lapp
#   ./build.sh clean      remove what it made
#
# Needs ports/rust built, and curl, git, gcc, patch, python3 and binutils: run
# it on Linux or in WSL. The pack is signed with $PACK_KEY (default
# ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
VERSION=0.17.0
URL=https://github.com/sharkdp/hexyl/archive/refs/tags/v$VERSION.tar.gz
SHA256=72fa17397ad187eec6b295d02c7caabbb209a6e0d5706187b8a599bd5df8615e
PROGRAM=hexyl
# It has none.
FEATURES=""
PROFILE=release
. "$HERE/../rust/port.sh"
port_main "$@"
