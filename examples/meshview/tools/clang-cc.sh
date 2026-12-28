#!/bin/sh
# clang-cc.sh - LLVM's clang as leptos-cc's CC, for building on a machine
# without gcc (Windows with Git Bash, macOS): any clang that can target
# x86-64 Linux will do, an Android NDK's included.
#
#   LLVM_BIN=/path/to/llvm/bin make CC_WRAP=tools/clang-cc.sh LD_WRAP=tools/lld.sh
#
# leptos-cc asks its CC for libgcc; clang's own builtins stand in for it.
BIN=${LLVM_BIN:-$(dirname "$(command -v clang)")}
case "$1" in
-print-libgcc-file-name)
    res=$("$BIN/clang" -print-resource-dir)
    for f in "$res"/lib/linux/libclang_rt.builtins-x86_64*.a "$res"/lib/x86_64-unknown-linux-gnu/libclang_rt.builtins.a; do
        [ -f "$f" ] && { echo "$f"; exit 0; }
    done
    echo "clang-cc.sh: no clang builtins library for x86-64 Linux in $res" >&2
    exit 1 ;;
esac
exec "$BIN/clang" --target=x86_64-linux-gnu -Wno-unused-command-line-argument "$@"
