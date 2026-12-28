#!/bin/sh
# mkpatch.sh SRC - leptos.patch again, from the changes in SRC (work/src, where
# build.sh commits the pristine files). The new files are in files/.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
git -C "${1:-$HERE/work/src}" --git-dir="${GITDIR:-${1:-$HERE/work/src}.git}" \
    --work-tree="${1:-$HERE/work/src}" diff --no-color --no-ext-diff -- \
    compiler library src ':!library/vendor/*/.cargo-checksum.json' > "$HERE/leptos.patch"
