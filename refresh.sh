#!/bin/sh
# refresh.sh - bring this repository up to a LeptOS version: take over what
# LeptOS's build makes (`make devkit` in the LeptOS source).
#
#   ./refresh.sh <made devkit>         the folder: devkit/ in the LeptOS source
#
# From there come include/, lib/, sim/, lua/, templates/, licenses/, cmake/,
# the documents and the tools of LeptOS, and VERSION. .devkit lists the files
# taken last time: those that are gone there go here too. Everything else in
# this repository is its own and stays: the ports, the examples, README.md,
# bin/leptos-c++, bin/leptos-clang, bin/leptos-test, docs/cpp.md and so on,
# and what the ports have installed (include/c++, lib/libc++.a, ...), which
# they build again when it no longer fits (ports/deps.sh).
#
# lib/, sim/, bin/mkpack and bin/packkey are programs and not in git: in a
# fresh clone this script puts them there.
set -e
cd "$(dirname "$0")"
FROM=$(cd "${1:?usage: refresh.sh <made devkit>}" && pwd)
[ "$FROM" != "$PWD" ] && [ -f "$FROM/.devkit" ] && [ -f "$FROM/lib/crt1.o" ] && [ -f "$FROM/bin/mkpack" ] || {
    echo "refresh.sh: $FROM is not a devkit made by LeptOS's build" >&2; exit 1; }

new=$(mktemp)
trap 'rm -f "$new"' EXIT
(cd "$FROM" && find include lib lua templates licenses cmake docs bin VERSION -type f) | LC_ALL=C sort > "$new"

# One of LeptOS's files with the name of one of this repository's?
while read -r f; do
    [ ! -e "$f" ] || grep -qxF "$f" .devkit || cmp -s "$f" "$FROM/$f" || {
        echo "refresh.sh: $f is this repository's own, and LeptOS has one now too" >&2; exit 1; }
done < "$new"

while read -r f; do
    case $f in ''|/*|*..*) continue ;; esac
    grep -qxF "$f" "$new" || { echo "gone: $f"; rm -f "$f"; }
done < .devkit
mkdir -p lib                        # (a fresh clone has none)
find include docs lua templates licenses lib -type d -empty -delete
tar -C "$FROM" -cf - -T "$new" | tar -xf -
cp "$new" .devkit

# The simulator: all of it.
if [ -d "$FROM/sim" ]; then
    rm -rf sim
    cp -r "$FROM/sim" sim
fi

# The C++ compiler links the same libraries as leptos-cc, in the same order.
libs=$(sed -n 's/^SYSLIBS="\(.*\)"$/\1/p' bin/leptos-cc)
[ -n "$libs" ] && sed -i "s/^SYSLIBS=.*/SYSLIBS=\"$libs\"/" bin/leptos-c++

cat VERSION
echo "README.md is this repository's own: see what is new in $FROM/README.md"
