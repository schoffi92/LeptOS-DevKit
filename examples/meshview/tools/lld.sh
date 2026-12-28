#!/bin/sh
# lld.sh - LLVM's ld.lld as leptos-cc's LD (see clang-cc.sh). lld spells
# GNU ld's -Ttext-segment as --image-base.
BIN=${LLVM_BIN:-$(dirname "$(command -v ld.lld)")}
for a; do
    shift
    case "$a" in
    -Ttext-segment=*) set -- "$@" "--image-base=${a#-Ttext-segment=}" ;;
    *) set -- "$@" "$a" ;;
    esac
done
# Git Bash would turn the interpreter's path into a Windows one
export MSYS2_ARG_CONV_EXCL="/lib/ld.so"
exec "$BIN/ld.lld" "$@"
