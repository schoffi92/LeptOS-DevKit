#!/bin/sh
# build.sh - ripgrep for LeptOS, as a pack (ripgrep.lapp): /apps/ripgrep/bin/rg once
# installed.
#
#   ./build.sh            fetch, patch, build: ripgrep.lapp
#   ./build.sh clean      remove what it made
#
# Needs ports/rust built, and curl, git, gcc, patch, python3 and binutils: run
# it on Linux or in WSL. The pack is signed with $PACK_KEY (default
# ~/.config/leptos/pack.key) if that exists (docs/pack_keys.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
VERSION=16.0.0
URL=https://github.com/BurntSushi/ripgrep/archive/refs/tags/$VERSION.tar.gz
SHA256=17e7a1a0db80ed9618a0963c7ae4aecb8fce25c70cf7ebed514daf2b38a0d153
PROGRAM=rg
export PCRE2_SYS_STATIC=1       # the PCRE2 it brings, not one of this machine
FEATURES="--features pcre2"
PROFILE=release-lto
. "$HERE/../rust/port.sh"
port_main "$@"
