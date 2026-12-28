#!/bin/bash
# run_host_tests.sh - the port's checks, on Linux or in WSL (./build.sh first).
# The programs are the ones LeptOS would run, byte for byte: test/shim makes a
# libc.so.2 that takes LeptOS's calls (its types, sizes and numbers) and does
# them with Linux's, and Linux's ld.so starts them on it.
#
#   test/run_host_tests.sh        build and check test/checks and test/cmod
#
# TMPDIR=folder: where to build (about 200 MB). Needs gcc, nm and readelf.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../../.." && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
bad=0
fail() { echo "FAILED $*"; bad=1; }

bash "$HERE/shim/build.sh" "$OUT/shim"
cp -r "$HERE/checks" "$HERE/cmod" "$OUT/"
export CARGO_TARGET_DIR=$OUT/target
for p in checks cmod; do
    (cd "$OUT/$p" && "$HERE/../leptos-cargo" build --release --quiet)
done
P=$OUT/target/x86_64-unknown-leptos/release

# ---- What ld.so will see -----------------------------------------------------
nm -D --defined-only "$DK/lib/libc.so" | awk '{print $3}' | sort -u > "$OUT/has"
{ cat "$OUT/shim/exports"; grep -v '^#' "$HERE/shim/same.txt"; } | sort -u > "$OUT/known"
for f in checks libcmod.so; do
    nm -D "$P/$f" | awk '$(NF-1) ~ /^[Uvw]$/ && NF == 2 {print $NF}' | sort -u > "$OUT/uses"
    [ -s "$OUT/uses" ] || fail "$f: no imports read"
    x=$(comm -23 "$OUT/uses" "$OUT/has" | tr '\n' ' ')
    [ -z "$x" ] || fail "$f imports what LeptOS's libc.so has not: $x"
    x=$(comm -23 "$OUT/uses" "$OUT/known" | tr '\n' ' ')
    [ -z "$x" ] || fail "$f uses what the shim does not know (shim/same.txt): $x"
    x=$(readelf -rW "$P/$f" | grep -oE 'R_X86_64_[A-Z0-9_]+' | sort -u |
        grep -vxE 'R_X86_64_(RELATIVE|64|GLOB_DAT|JUMP_SLOT|COPY|DTPMOD64|DTPOFF64|TPOFF64)' || true)
    [ -z "$x" ] || fail "$f: relocations LeptOS's ld.so does not do: $x"
    x=$(readelf -dW "$P/$f" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ')
    [ "$x" = "libc.so.2 " ] || fail "$f needs: $x"
done
readelf -lW "$P/checks" | grep -q 'interpreter: /lib/ld.so' || fail "checks: its interpreter"
[ $bad = 0 ] && echo "ok     imports, relocations"

# ---- Runs --------------------------------------------------------------------
run() { timeout 60 /lib64/ld-linux-x86-64.so.2 --library-path "$OUT/shim" "$P/checks" "$@"; }
parts="memory threads tls panics files processes net time environment"
for p in $parts; do
    (run "$p" > "$OUT/$p.log" 2>&1 && echo pass > "$OUT/$p.ok") &
done
(run shared "$P/libcmod.so" > "$OUT/shared.log" 2>&1 && echo pass > "$OUT/shared.ok") &
wait
for p in $parts shared; do
    cat "$OUT/$p.log"
    [ -f "$OUT/$p.ok" ] && grep -q "^ok     $p" "$OUT/$p.log" || fail "$p"
done
exit $bad
