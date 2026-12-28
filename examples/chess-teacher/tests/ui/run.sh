#!/bin/sh
# run.sh [part...] - use the real app in the simulator with mouse and
# keyboard (drive.lua, as root: only the desktop's user or root may take
# pictures of the screen), each part on a disk of its own, all at once.
# Pictures: $SHOTS (default: build/shots).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(cd "$HERE/../.." && pwd)
DK=$(cd "$APP/../.." && pwd)
WORK=${WORK:-$APP/build/ui}
SHOTS=${SHOTS:-$APP/build/shots}
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
mkdir -p "$WORK" "$SHOTS"
pids=
for part in ${*:-practise keys ending game}; do
    (
        export LEPTOS_SIM_STATE="$WORK/$part"
        "$DK/bin/leptos-sim" --fresh -- true >/dev/null 2>&1
        tmp=$LEPTOS_SIM_STATE/root/tmp
        cp "$HERE/drive.lua" "$tmp/drive.lua"
        timeout 100 "$DK/bin/leptos-sim" --as 0 --mount "$APP/chess-teacher.lapp" -- \
            lua --pack /apps/chess-teacher /tmp/drive.lua "$part"
    ) >"$WORK/$part.log" 2>&1 &
    pids="$pids $!:$part"
done
fail=0
for p in $pids; do
    part=${p##*:}
    if wait "${p%%:*}" && grep -q "^DONE" "$WORK/$part.log"; then echo "$part: $(grep -c '^PASS' "$WORK/$part.log") passed"
    else fail=1; echo "$part: FAILED"; grep -vE "^PASS|^[a-z]+: " "$WORK/$part.log"; tail -2 "$WORK/$part.log"; fi
    cp "$WORK/$part"/root/tmp/*.png "$SHOTS" 2>/dev/null || true
done
exit $fail
