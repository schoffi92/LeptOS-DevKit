#!/bin/bash
# run_host_tests.sh - ripgrep's checks, on Linux or in WSL (../build.sh first).
# The pack's own program runs, on a C library that behaves as LeptOS's
# (ports/rust/test/shim): what LeptOS needs is checked here, and ripgrep's own
# tests run too.
HERE=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM=rg
. "$HERE/../rust/test/program.sh"
rg() { (cd "$D" && $CLEAN SHIM_CPUS="${CPUS:-1}" "$OUT/rg" "$@" 2>&1); }
D=$OUT/d; mkdir "$D"

check "version" "ripgrep 16.0.0" "$(rg --version | head -1)"
check "PCRE2" "a1" "$(cd "$D"; echo 'a1 b2' | $CLEAN "$OUT/rg" -oP '\w(?=1)1')"

# An open file is known by a number of 16 bits only. It must not hide another.
twins "$D/twins" out other
echo needle > "$D/twins/other"; echo needle > "$D/twins/third"
(cd "$D/twins" && $CLEAN "$OUT/rg" needle . 2>&1 >> out)
check "a file numbered like the output" "./other:needle ./third:needle" "$(sort "$D/twins/out" | xargs)"
(cd "$D/twins" && echo a longer needle > out && $CLEAN SHIM_CPUS=4 "$OUT/rg" needle . 2>&1 >> out)
check "the output itself is not searched" 3 "$(wc -l < "$D/twins/out")"
rm -r "${D:?}/twins"

mkdir -p "$D/loop/in/deep"; echo needle > "$D/loop/in/deep/f"; ln -s ../.. "$D/loop/in/deep/up"
check "-L stops at a loop" "loop/in/deep/f:needle" "$(rg -L needle loop | grep -v 'File system loop')"
check "-L reports it" 1 "$(rg -L needle loop | grep -c 'File system loop')"

# 32 descriptors, 63 threads
for i in $(seq 40); do mkdir -p "$D/many/$i/a/b/c"; echo '*.no' > "$D/many/$i/.ignore"
    for j in 1 2 3 4 5; do echo needle > "$D/many/$i/a/b/c/$j"; done; done
for j in 1 12 200; do check "-j $j" 200 "$(rg -j $j needle many | grep -c ':needle$')"; done

gzip -c "$D/loop/in/deep/f" > "$D/z.gz"
check "-z" "needle" "$(rg -z needle z.gz)"
printf '#!/bin/sh\ntr a-z A-Z < "$1"\n' > "$D/up.sh"; chmod +x "$D/up.sh"
check "--pre" "NEEDLE" "$(rg --pre ./up.sh NEEDLE loop/in/deep/f)"
for i in $(seq 30); do cp "$D/z.gz" "$D/many/$i/z.gz"; done
for k in $(seq 15); do rg -j 12 -z -g '*.gz' needle many; done > "$D/zs"
check "-z with threads, 15 times" "450 450" "$(grep -c ':needle$' "$D/zs") $(wc -l < "$D/zs")"

check "host name in links" 1 "$(rg --color always --hyperlink-format 'file://{host}{path}' needle loop/in/deep/f -H | grep -c "file://$(hostname)/")"
check "--mmap reads instead" "needle" "$(rg --mmap needle loop/in/deep/f)"
seq 200000 > "$D/long"
check "a reader that leaves" "1" "$(rg . long | head -1)"
check "nested groups on a small stack" "x" "$(cd "$D"; echo x | $CLEAN "$OUT/rg" "$(printf '(%.0s' $(seq 200))x$(printf ')%.0s' $(seq 200))")"
check "a big class" "0" "$(rg -c '\w{40}' long > /dev/null; echo $(( $? - 1 )))"
check "no file is found" 1 "$(rg nothing-like-it loop > /dev/null; echo $?)"
check "a folder it may not read" 2 "$(if [ "$(id -u)" = 0 ]; then echo 2; else mkdir "$D/shut"; chmod 0 "$D/shut"; rg x shut > /dev/null; echo $?; chmod 700 "$D/shut"; fi)"

# Not these five: without memory maps a match in a binary file is reported in
# other words, as on macOS, where ripgrep leaves the same tests out.
export PCRE2_SYS_STATIC=1
upstream CARGO_BIN_EXE_rg "--features pcre2" --skip binary::mmap_
finish
