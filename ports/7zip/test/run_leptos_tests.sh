#!/bin/bash
# run_leptos_tests.sh - the pack's 7zz with LeptOS's own C library, in the
# simulator on Linux or WSL (../build.sh first). Its partners are this
# machine's Python (zip, tar, gz, bz2, xz).
HERE=$(cd "$(dirname "$0")/.." && pwd)
. "$HERE/../simulator.sh"
D=$ROOT/tmp/t; S=$D/src; mkdir -p "$S/sub/deep" "$S/none"
seq 200000 > "$S/text"; head -c 1000000 /dev/urandom > "$S/random"; : > "$S/empty"
for i in $(seq 200); do echo $i > "$S/sub/deep/f$i"; done
echo ü > "$S/sub/árvíztűrő"; ln -s text "$S/link"; echo x > "$S/run"; chmod 750 "$S/run"
# Thousands of files, for two of them to share the 16 bits of a number that stat tells
mkdir "$D/many"; python3 -c "
import sys
for i in range(3000): open(sys.argv[1] + '/%d' % i, 'w').write(str(i))" "$D/many"
simulate <<'S'
cd /tmp/t
for t in 7z zip tar; do echo "== pack $t"; $R/7zz a -snl a.$t src > /dev/null; echo $?; $R/7zz t a.$t | grep Everything; $R/7zz x -oo.$t a.$t > /dev/null; echo $?; done
echo "== single"; for t in gz bz2 xz; do $R/7zz a text.$t src/text > /dev/null; echo $?; done
echo "== password"; $R/7zz a -psecret -mhe=on p.7z src > /dev/null; echo $?; $R/7zz t -psecret p.7z | grep Everything; $R/7zz t -pwrong p.7z > /dev/null 2>&1; echo $?
echo "== methods"; for m in LZMA PPMd BZip2 Deflate; do $R/7zz a -m0=$m m-$m.7z src > /dev/null; $R/7zz t m-$m.7z | grep Everything; done
echo "== update"; echo new > src/new; $R/7zz u a.7z src > /dev/null; $R/7zz l a.7z | grep -c 'src/new'; $R/7zz d a.7z src/new > /dev/null; $R/7zz l a.7z | grep -c 'src/new'; rm src/new
echo "== volumes"; $R/7zz a -v300k v.7z src > /dev/null; ls v.7z.*; $R/7zz t v.7z.001 | grep Everything
echo "== stdout"; $R/7zz e -so a.zip src/text | wc -l
echo "== hash"; $R/7zz h -scrcSHA256 src/text | grep '^SHA256'
echo "== many"; $R/7zz a many.tar many > /dev/null; echo $?
echo "== broken"; echo nothing > bad.7z; $R/7zz t bad.7z > /dev/null 2>&1; echo $?
echo "== benchmark"; $R/7zz b 1 -md18 | grep -c '^Tot:'
echo "== end"
S
for t in 7z zip tar; do
    check "$t: packs, tests, unpacks" "0 Everything is Ok 0" "$(part "pack $t" | xargs)"
    check "$t: the same tree" "" "$(diff -r --no-dereference "$S" "$D/o.$t/src" 2>&1 | head -5)"
    check "$t: permissions" 750 "$(stat -c %a "$D/o.$t/src/run")"
done
check "gz, bz2, xz" "0 0 0" "$(part single | xargs)"
check "Python unpacks gz, bz2, xz, zip, tar" "ok ok ok ok ok" "$(cd "$D" && python3 -I - <<'P'
import bz2, gzip, lzma, tarfile, zipfile
want = open('src/text', 'rb').read()
print(*('ok' if x == want else 'bad' for x in (gzip.open('text.gz').read(), bz2.open('text.bz2').read(), lzma.open('text.xz').read(),
    zipfile.ZipFile('a.zip').read('src/text'), tarfile.open('a.tar').extractfile('src/text').read())))
P
)"
check "a password" "0 Everything is Ok 2" "$(part password | xargs)"
check "LZMA, PPMd, BZip2, Deflate" 4 "$(part methods | grep -c Everything)"
check "adding and deleting" "1 0" "$(part update | xargs)"
check "volumes" "4 1" "$(part volumes | grep -o 'v.7z.0' | wc -l) $(part volumes | grep -c Everything)"
check "to standard output" 200000 "$(part stdout | xargs)"
check "SHA-256" "$(sha256sum < "$S/text" | cut -c1-64)" "$(part hash | grep -o '[0-9a-f]\{64\}' | head -1)"
check "3000 files: none taken for a link to another" "0 3000 0" "$(part many | xargs) $(python3 -I -c "
import sys, tarfile
m = [x for x in tarfile.open(sys.argv[1]) if not x.isdir()]
print(sum(x.isfile() for x in m), sum(x.islnk() for x in m))" "$D/many.tar")"
check "not an archive" 2 "$(part broken)"
check "the benchmark" 1 "$(part benchmark)"
[ $bad = 0 ] || tail -c 3000 "$W/out"
finish
