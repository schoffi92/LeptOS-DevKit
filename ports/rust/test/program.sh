# program.sh - what test/run_host_tests.sh of a port of a Rust program shares.
# The program is the one of the pack, byte for byte, on the test shim (see
# run_host_tests.sh here): it is sourced, with HERE the port's folder and
# PROGRAM its name.
#
#   $OUT/PROGRAM             a script that runs it (with $OUT/bin first in PATH)
#   check NAME WANT GOT      compares
#   upstream ENV FEATURES FILTERS...
#                            builds the project's own tests for this machine and
#                            runs them on that script, with one CPU as on
#                            LeptOS, and with 12: ENV=the variable they take it from
#                            (TESTS: which of its test programs, if there are several)
#   finish                   says how it went
RUST=$(cd "${HERE:?}/../rust" && pwd)
DK=$(cd "$RUST/../.." && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "${OUT:?}"' EXIT
good=0 bad=0
fail() { echo "FAILED $*"; bad=$((bad + 1)); }
check() {
    if [ "$2" = "$3" ]; then good=$((good + 1)); else fail "$1"; diff <(echo "$2") <(echo "$3") | head -20; fi
}
finish() { echo "$good checks passed, $bad failed"; [ $bad = 0 ]; exit; }

P=$HERE/build/$PROGRAM
[ -f "$P" ] || { echo "run $HERE/build.sh first" >&2; exit 1; }
mkdir "$OUT/shim" "$OUT/bin"
bash "$RUST/test/shim/build.sh" "$OUT/shim"
cp "$P" "$OUT/bin/"
printf '#!/bin/sh\nexec /lib64/ld-linux-x86-64.so.2 --library-path %s %s "$@"\n' \
    "$OUT/shim" "$OUT/bin/$PROGRAM" > "$OUT/$PROGRAM"
chmod +x "$OUT/$PROGRAM" "$OUT/bin/$PROGRAM"
# LeptOS starts a program with 4096 bytes of arguments and environment.
CLEAN="env -i PATH=/usr/bin:/bin HOME=$OUT/home TMPDIR=/tmp USER=$(id -un)"
mkdir "$OUT/home"

# ---- What ld.so will see -----------------------------------------------------
nm -D --defined-only "$DK/lib/libc.so" | awk '{print $3}' | sort -u > "$OUT/has"
{ cat "$OUT/shim/exports"; grep -v '^#' "$RUST/test/shim/same.txt"; } | sort -u > "$OUT/known"
nm -D "$P" | awk '$(NF-1) ~ /^[Uvw]$/ && NF == 2 {print $NF}' | sort -u > "$OUT/uses"
[ -s "$OUT/uses" ] || fail "no imports read"
check "imports LeptOS's libc.so has" "" "$(comm -23 "$OUT/uses" "$OUT/has")"
check "imports the shim knows" "" "$(comm -23 "$OUT/uses" "$OUT/known")"
check "relocations LeptOS's ld.so does" "" "$(readelf -rW "$P" | grep -oE 'R_X86_64_[A-Z0-9_]+' | sort -u |
    grep -vxE 'R_X86_64_(RELATIVE|64|GLOB_DAT|JUMP_SLOT|COPY|DTPMOD64|DTPOFF64|TPOFF64)')"
check "libraries" "libc.so.2" "$(readelf -dW "$P" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')"
check "interpreter" "/lib/ld.so" "$(readelf -lW "$P" | sed -n 's/.*interpreter: \(.*\)\]/\1/p')"

# ---- The project's own tests -------------------------------------------------
upstream() {
    local var=$1 features=$2 t cpus n
    shift 2
    sh "$HERE/build.sh" source "$OUT/tree" || { fail "source"; return; }
    # On a Windows drive git does not see which files are programs.
    grep -rlIZ -m1 '^#!' "$OUT/tree/src/tests" | xargs -0 -r chmod +x
    (cd "$OUT/tree/src" && CARGO_BUILD_TARGET=x86_64-unknown-linux-gnu sh "$RUST/leptos-cargo" \
        --config "$OUT/tree/crates/config.toml" test --no-run -j "${JOBS:-6}" $features --test "${TESTS:-*}" \
        > "$OUT/tests.log" 2>&1) || { tail -20 "$OUT/tests.log"; fail "building the tests"; return; }
    t=$(sed -n 's/.*Executable.*(\(.*\))$/\1/p' "$OUT/tests.log")
    # Some tests know where cargo put the program, and do not ask for it.
    printf '#!/bin/sh\necho >> %s\nexec %s "$@"\n' "$OUT/ran" "$OUT/$PROGRAM" > "$OUT/counted"
    chmod +x "$OUT/counted"; : > "$OUT/ran"
    find "$OUT/tree/src/target" -name "$PROGRAM" -type f -perm -u+x > "$OUT/built"
    while read -r n; do cp --remove-destination "$OUT/counted" "$n"; done < "$OUT/built"
    for cpus in 1 12; do
        mkdir "$OUT/tmp.$cpus"
        (cd "$OUT/tree/src" && $CLEAN TMPDIR="$OUT/tmp.$cpus" SHIM_CPUS=$cpus CARGO_MANIFEST_DIR="$OUT/tree/src" "$var=$OUT/counted" "$t" --test-threads 5 "$@") \
            > "$OUT/upstream.$cpus" 2>&1 &
    done
    wait
    check "the tests ran the pack's program" yes "$([ "$(wc -l < "$OUT/ran")" -gt 20 ] && echo yes)"
    for cpus in 1 12; do
        n=$(grep -aoE '[0-9]+ passed; [0-9]+ failed' "$OUT/upstream.$cpus")
        echo "upstream's tests, $cpus CPU(s): $n"
        case $n in
        "0 passed"*|"") tail -5 "$OUT/upstream.$cpus"; fail "upstream's tests did not run" ;;
        *" 0 failed") good=$((good + 1)) ;;
        *) grep -a -A25 '^---- ' "$OUT/upstream.$cpus" | head -80; fail "upstream's tests" ;;
        esac
    done
}

# Two files whose numbers have the same low 16 bits, which is all of a number
# that LeptOS's stat tells: twins DIR NAME1 NAME2
twins() {
    mkdir -p "$1"
    python3 - "$@" <<'P'
import os, sys
d, a, b = sys.argv[1:]
seen = {}
for i in range(70000):
    f = f'{d}/t{i}'
    os.close(os.open(f, os.O_CREAT | os.O_WRONLY))
    n = os.stat(f).st_ino & 0xffff
    if n in seen:
        os.rename(seen[n], f'{d}/{a}'); os.rename(f, f'{d}/{b}')
        break
    seen[n] = f
else:
    sys.exit('no twins')
for f in os.listdir(d):
    if f not in (a, b): os.unlink(f'{d}/{f}')
P
}
