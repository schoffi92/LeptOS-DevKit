# SPDX-License-Identifier: GPL-2.0-only
# devkit.sh - finds LeptOS's devkit, which the build and the tests need: DK is
# $LEPTOS_DEVKIT, or else the folder LeptOS-DevKit beside this repository.
# Sourced with HERE this repository's folder.
DK=${LEPTOS_DEVKIT:-$HERE/../LeptOS-DevKit}
[ -f "$DK/bin/leptos-cc" ] || {
    echo "No LeptOS devkit in $DK: set LEPTOS_DEVKIT to its folder" >&2
    exit 1
}
DK=$(cd "$DK" && pwd)
