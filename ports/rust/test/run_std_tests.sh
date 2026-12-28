#!/bin/bash
# run_std_tests.sh - std's own tests, built for LeptOS and run on the test shim
# (as run_host_tests.sh does), by x.py in the source ../build.sh built:
#
#   WORK=folder test/run_std_tests.sh     (the WORK build.sh had)
#
# Two tests fail, for what LeptOS is: fs::tests::fchmod_works (it has no fchmod)
# and exitstatus_debug_display_tests (which expects no "(core dumped)"). LeptOS's
# limits, 63 threads and 32 descriptors, are lifted: the stress tests need more.
# After it, build.sh builds std once more: the linker set here is another one.
HERE=$(cd "$(dirname "$0")" && pwd)
DK=$(cd "$HERE/../../.." && pwd)
WORK=${WORK:-$HERE/../work}
OUT=$WORK/stdtest
set -e
mkdir -p "$OUT"
bash "$HERE/shim/build.sh" "$OUT/shim"
# x.py gives options as for gcc, and its sysroot has no crt1.o and libc.so.
cat > "$OUT/ld" <<X
#!/bin/bash
a=()
for x in "\$@"; do
    case \$x in
        crt1.o) a+=("$DK/lib/crt1.o") ;;
        -Wl,*) IFS=, read -ra p <<< "\${x#-Wl,}"; a+=("\${p[@]}") ;;
        *) a+=("\$x") ;;
    esac
done
exec ld "\${a[@]}" -L"$DK/lib"
X
chmod +x "$OUT/ld"
cd "$WORK/src"
sed "s#^linker = \"ld\"#linker = \"$OUT/ld\"#" "$WORK/bootstrap.toml" > bootstrap.toml
export BOOTSTRAP_SKIP_TARGET_SANITY=1 SHIM_NO_LIMITS=1
export CARGO_TARGET_X86_64_UNKNOWN_LEPTOS_RUNNER="/lib64/ld-linux-x86-64.so.2 --library-path $OUT/shim"
python3 x.py test library/std --stage 1 --target x86_64-unknown-leptos --no-doc --no-fail-fast \
    -- --test-threads=4 > "$OUT/log" 2>&1 || true
grep -E '^test result|^error|\.\.\. (F|FAILED)$' "$OUT/log" ||
    { tail -20 "$OUT/log"; exit 1; }
[ "$(grep -E '\.\.\. (F|FAILED)$' "$OUT/log" | grep -vcE 'fchmod_works|exitstatus_debug_display_tests')" = 0 ] &&
    ! grep -q '^error: could not compile' "$OUT/log" && grep -q '^test result: ok' "$OUT/log"
