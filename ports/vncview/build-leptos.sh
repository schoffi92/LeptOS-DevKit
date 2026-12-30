#!/bin/sh
# build-leptos.sh - vncview.lapp, built on LeptOS itself: the viewer of
# ports/vnc, which has everything but the source LeptOS's devkit fetches.
set -e
[ -e upstream/patched ] || {
    (cd upstream && patch -p1 < ../../vnc/leptos.patch)
    : > upstream/patched
}
exec sh ../vnc/build-leptos.sh vncview
