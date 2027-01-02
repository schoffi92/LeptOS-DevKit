#!/bin/sh
# scpt.sh - tests scpt and software-root on another system than LeptOS, or on
# LeptOS without touching it: both built with -DSW_TEST, below $SW_ROOT.
#   sh test/scpt.sh [folder of the devkit's bin/] ; needs python3 and git
bin=$(cd "${1:-../../bin}" && pwd); w=/tmp/scpt-test-$$; mkdir $w || exit 1
export SW_ROOT=$w/root HOME=$w/home GIT_CONFIG_NOSYSTEM=1 PYTHONDONTWRITEBYTECODE=1
fails=0; r=$w/repo; port=${PORT:-$((20000 + $$ % 20000))}
mkdir -p $HOME $SW_ROOT/etc $SW_ROOT/lib $SW_ROOT/var/lib/pkg $SW_ROOT/usr/local $w/fake $r/packs $r/patches
printf 'NAME=LeptOS\nVERSION_ID="2027.1"\n' > $SW_ROOT/etc/os-release; : > $SW_ROOT/lib/libz.so.1
ok() { echo "PASS $1"; }
bad() { echo "FAIL $1"; fails=$((fails + 1)); sed 's/^/     /' $w/log; }
good() { what=$1; shift; if "$@" > $w/log 2>&1; then ok "$what"; else bad "$what"; fi; }
no() { what=$1; text=$2; shift 2; if "$@" > $w/log 2>&1; then bad "$what (accepted)"; elif grep -q "$text" $w/log; then ok "$what"; else bad "$what"; fi; }
says() { what=$1; text=$2; shift 2; "$@" > $w/log 2>&1; if grep -q -- "$text" $w/log; then ok "$what"; else bad "$what"; fi; }
is() { if [ "$2" = "$3" ]; then ok "$1"; else echo "got $2, not $3" > $w/log; bad "$1"; fi; }
here() { if [ -e "$SW_ROOT$2" ]; then ok "$1"; else ls -lR $SW_ROOT/usr $SW_ROOT/var > $w/log; bad "$1"; fi; }
gone() { if [ ! -e "$SW_ROOT$2" ]; then ok "$1"; else echo "$2 is there" > $w/log; bad "$1"; fi; }

# Stand-ins for pkg and lpatch, which have tests of their own in LeptOS.
cat > $w/fake/pkg <<'X'
#!/bin/sh
echo "pkg $*" >> $SW_ROOT/calls
case $1 in
install) [ "$2" = --key ] && grep -q "$(cat $SW_ROOT/../want.key)" "$3" || exit 4
  n=$(python3 -c "import zipfile,json,sys;print(json.loads(zipfile.ZipFile(sys.argv[1]).read('manifest.json'))['name'])" $4)
  cp $4 $SW_ROOT/var/lib/pkg/$n.lapp; enter $n /var/lib/pkg/$n.lapp;;
remove) rm -f $SW_ROOT/var/lib/pkg/$2.lapp; enter $2;;
esac
X
# pkg's registry: NAME is now FILE's, or gone.
cat > $w/fake/enter <<'X'
#!/bin/sh
g=$SW_ROOT/var/lib/pkg/registry; touch $g; grep -v "^$1 " $g > $g.new; [ -z "$2" ] || echo "$1 1 native-app /apps/$1 $2" >> $g.new; mv $g.new $g
X
cat > $w/fake/lpatch <<'X'
#!/bin/sh
echo "lpatch $*" >> $SW_ROOT/calls
grep -q "$(cat $SW_ROOT/../system.want)" "$4" || exit 4
v=$(python3 -c "import zipfile,json,sys;print(json.loads(zipfile.ZipFile(sys.argv[1]).read('manifest.json'))['to'])" $2)
sed "s/VERSION_ID=.*/VERSION_ID=\"$v\"/" $SW_ROOT/etc/os-release > $SW_ROOT/etc/os && mv $SW_ROOT/etc/os $SW_ROOT/etc/os-release
X
chmod 755 $w/fake/*; export PATH=$w/fake:$PATH
for k in app system other next; do minisign -G -W -s $w/$k.key -p $w/$k.pub > /dev/null 2>\&1 || exit 1; done
key() { grep -v comment $w/$1.pub; }
key app > $w/want.key; key system > $w/system.want

(cd $w && exec python3 -m http.server --bind 127.0.0.1 $port > $w/server.log 2>&1) & server=$!
trap 'kill $server 2>/dev/null; rm -rf $w' EXIT
sleep 1

repo() { cat > $r/repo.json <<X
{ "id": "${1:-test}", "title": "Test apps", "app_key": "$w/app.key", "app_pub": "$w/app.pub",
  "system_key": "$w/system.key", "system_pub": "$w/system.pub" }
X
}
# pack DIR NAME VERSION [KEY [MORE MANIFEST [EXTRA FILES]]]
pack() {
    n=$2; d=$1; v=$3; k=${4:-app}; shift 3; more=$2; extra=$3
    printf '{ "format": 1, "name": "%s", "version": "%s", "type": "native-app", "title": "The %s", "description": "Does it.", "entry": { "exec": "bin/%s", "args": [] }, "permissions": [], "needs": [ "libz.so.1" ]%s, "files": [ { "path": "bin/%s", "mode": "4755", "uid": 0, "gid": 0 }' $n $v $n $n "$more" $n > $w/m.json
    set --; for x in $extra; do echo "$x of $v" > $w/$(basename $x); set -- "$@" "$x=$w/$(basename $x)"; printf ', { "path": "%s", "mode": "0644", "uid": 0, "gid": 0 }' $x >> $w/m.json; done
    echo ' ] }' >> $w/m.json; echo "$n $v" > $w/prog
    PACK_KEY=$w/$k.key $bin/mkpack $d/packs/$n.lapp $w/m.json bin/$n=$w/prog "$@" > $w/log 2>&1 || { cat $w/log; exit 1; }
}
index() { ./mkrepo ${1:-$r} > $w/mk.log 2>&1 || { cat $w/mk.log; exit 1; }; }
S=', "system": true'; url=http://127.0.0.1:$port
repo; pack $r one 1.0 app "$S" "etc/one.conf share/one/data"; pack $r two 1.0; pack $r three 1.0; index
./scpt --plain source > $w/log 2>&1; is "no source at first" "$(cat $w/log)" ""
no "a source over http" "https" ./scpt -y source add http://example.org/x/ $(key app)
no "an address with a user" "https" ./scpt -y source add https://good.org@evil.org/ $(key app)
no "the wrong key" "not signed with this key" ./scpt -y source add $url/repo $(key other)
no "one key for both" "keys of their own" ./scpt -y source add $url/repo $(key app) $(key app)
if echo n | ./scpt source add $url/repo $w/app.pub > $w/log 2>&1; then bad "no is no"; else ok "no is no"; fi
gone "nothing was added" /etc/software/sources/test.conf
good "a source" ./scpt -y source add $url/repo $w/app.pub $w/system.pub
says "it is listed" "^test.*on.*packs" ./scpt --plain source
no "added twice" "already" ./scpt -y source add $url/repo $w/app.pub
says "search" "test/two 1.0" ./scpt search TWO
says "info" "Does it" ./scpt info one

good "install as an app" ./scpt -y install two
here "it is there" /var/lib/pkg/two.lapp
says "it is listed" "two.*1.0.*test.*app" ./scpt list
no "into /usr/local without \"system\"" "not made for" ./scpt -y install --local three
good "install into /usr/local" ./scpt -y install --local one
is "its program" "$(cat $SW_ROOT/usr/local/bin/one)" "one 1.0"
is "no setuid bit" "$(stat -c %a $SW_ROOT/usr/local/bin/one)" 755
gone "not as an app too" /var/lib/pkg/one.lapp

pack $r one 1.1 app "$S" "etc/one.conf share/one/new"; pack $r two 1.0a; index
says "nothing new before refresh" '^$' sh -c './scpt updates; echo'
good "refresh" ./scpt refresh
says "updates" "one 1.0 -> 1.1" ./scpt updates
says "1.0 -> 1.0a" "two 1.0 -> 1.0a" ./scpt updates
echo mine >> $SW_ROOT/usr/local/etc/one.conf
good "upgrade" ./scpt -y upgrade
is "the new program" "$(cat $SW_ROOT/usr/local/bin/one)" "one 1.1"
gone "an old file goes" /usr/local/share/one/data
here "a new one comes" /usr/local/share/one/new
is "a changed setting stays" "$(tail -1 $SW_ROOT/usr/local/etc/one.conf)" mine
here "the new one is beside it" /usr/local/etc/one.conf.new
good "undo" ./scpt undo one
is "the old program" "$(cat $SW_ROOT/usr/local/bin/one)" "one 1.0"
here "its file is back" /usr/local/share/one/data
no "undo twice" "no version before" ./scpt undo one
good "undo an app" ./scpt undo two
says "it is 1.0 again" "two  *1.0 " ./scpt list
good "from /usr/local to an app" ./scpt -y install --app one
gone "the files are gone" /usr/local/bin/one; here "the app is there" /var/lib/pkg/one.lapp
good "and back" ./scpt -y install --local one
here "the files are there" /usr/local/bin/one; gone "the app is gone" /var/lib/pkg/one.lapp
good "remove" ./scpt remove one
gone "nothing beside it" /usr/local/etc/one.conf.new; gone "all gone" /usr/local/bin/one; here "but the changed setting" /usr/local/etc/one.conf
gone "no empty folder" /usr/local/share/one; rm -f $SW_ROOT/usr/local/etc/one.conf*

# A failed upgrade leaves the version before where it is.
says "two is 1.0, and has been 1.0a" "two 1.0 -> 1.0a" ./scpt updates
good "upgrade two" ./scpt -y upgrade two
pack $r two 1.0b; index; ./scpt refresh > /dev/null
cp $w/fake/pkg $w/pkg.good; printf '#!/bin/sh\nexit 1\n' > $w/fake/pkg
no "an upgrade that fails" "not installed" ./scpt -y upgrade two; cp $w/pkg.good $w/fake/pkg
good "undo after it" ./scpt undo two; says "the version before" "two  *1.0 " ./scpt list
# An app that somebody removed with pkg.
rm $SW_ROOT/var/lib/pkg/two.lapp
says "removed with pkg" "removed with pkg" ./scpt list
says "no updates for it" '^$' sh -c './scpt updates; echo'
good "upgrade leaves it" ./scpt -y upgrade; gone "it stays away" /var/lib/pkg/two.lapp
good "but on request" ./scpt -y install two; here "it is back" /var/lib/pkg/two.lapp
# A library pack, and a program in /usr/local that needs it.
lib() {
    printf '{ "format": 1, "name": "lib", "version": "%s", "type": "library", "title": "A library", "files": [ { "path": "lib/libt.so.%s", "mode": "0755", "uid": 0, "gid": 0 } ], "permissions": [], "needs": [] }' $1 $2 > $w/m.json
    echo lib > $w/prog; PACK_KEY=$w/app.key $bin/mkpack $r/packs/lib.lapp $w/m.json lib/libt.so.$2=$w/prog > $w/log 2>&1 || { cat $w/log; exit 1; }
}
lib 1.0 1.0.0; index; ./scpt refresh > /dev/null
good "a library" ./scpt -y install lib
good "a program" ./scpt -y install --local one; printf 'ELF\0libc.so.1\0libt.so.1\0more' > $SW_ROOT/usr/local/bin/one
no "remove a library that is needed" "needs its libt.so.1: remove that first" ./scpt remove lib; here "it is still there" /var/lib/pkg/lib.lapp
lib 2.0 2.0.0; index; ./scpt refresh > /dev/null
no "one that is another library now" "does not have it" ./scpt -y upgrade lib
lib 1.1 1.1.0; index; ./scpt refresh > /dev/null; good "a newer one of the same" ./scpt -y upgrade lib
good "without the program" ./scpt remove one; good "the library may go" ./scpt remove lib; rm $r/packs/lib.lapp; index; ./scpt refresh > /dev/null

# What has to be refused.
mkdir -p $SW_ROOT/usr/local/bin; echo theirs > $SW_ROOT/usr/local/bin/one
no "a file that is there" "not this app" ./scpt -y install --local one
is "it is as it was" "$(cat $SW_ROOT/usr/local/bin/one)" theirs; rm $SW_ROOT/usr/local/bin/one
rmdir $SW_ROOT/usr/local/bin; ln -s $w/home $SW_ROOT/usr/local/bin
no "a link in the way" "no folder" ./scpt -y install --local one
rm $SW_ROOT/usr/local/bin
cp $r/packs/three.lapp $w/keep; echo x >> $r/packs/three.lapp
no "a longer pack" "not installed" ./scpt -y install three
python3 -c "import sys;d=bytearray(open(sys.argv[1],'rb').read());d[60]^=1;open(sys.argv[2],'wb').write(d)" $w/keep $r/packs/three.lapp
no "a changed pack" "another file" ./scpt -y install three
head -c 100 $w/keep > $r/packs/three.lapp; no "half a pack" "not installed" ./scpt -y install three
cp $w/keep $r/packs/three.lapp; good "the right one, then" ./scpt -y install three
c=$HOME/.cache/software/test
root() { ./software-root "$@" t1; e=$?; cat $SW_ROOT/var/lib/software/log; return $e; }
sed 's/Does it/Does IT/' $c/index.json > $w/index.json; cp $c/index.json.minisig $w/
no "not the app that the prompt named, at root" "is three, not one" root pack one test $c/index.json $w/keep app
printf 'pack\tthree\ttest\t%s\t%s\tapp\n' $c/index.json $w/keep > $w/list
no "nor in a list" "is not what the list has" root install one $w/list
no "nothing but packs in a list" "is no list of packs" sh -c "printf 'remove\\tthree\\n' > $w/l2; ./software-root install three $w/l2 t1; cat $SW_ROOT/var/lib/software/log; exit 1"
no "a changed index, at root" "not signed" root pack three test $w/index.json $w/keep app
mkdir -p $w/alt/packs; pack $w/alt three 1.0 app "" share/three/odd
no "another pack with its name, at root" "not the file" root pack three test $c/index.json $w/alt/packs/three.lapp app
cp $r/index.json $w/old.json; cp $r/index.json.minisig $w/old.json.minisig; index; good "refresh" ./scpt refresh
good "install with it" ./scpt -y install three
no "an older index, at root" "older than" root pack three test $w/old.json $w/keep app
cp $r/index.json $w/new.json; cp $r/index.json.minisig $w/new.json.minisig
cp $w/old.json $r/index.json; cp $w/old.json.minisig $r/index.json.minisig
no "an older index from the server" "older list" ./scpt refresh
python3 - $w/new.json $w/late.json <<'X'
import json, sys
j = json.load(open(sys.argv[1])); j["expires"] = 1000000000; j["serial"] += 5; json.dump(j, open(sys.argv[2], "w"))
X
minisign -S -s $w/app.key -m $w/late.json -t "leptos-index test $(python3 -c "import json;print(json.load(open('$w/late.json'))['serial'])")" > /dev/null
cp $w/late.json $r/index.json; cp $w/late.json.minisig $r/index.json.minisig
no "an index out of date" "out of date" ./scpt refresh
no "the same at root" "out of date" root pack three test $w/late.json $w/keep app
cp $w/new.json $r/index.json; cp $w/new.json.minisig $r/index.json.minisig
r2=$w/repo2; mkdir -p $r2/packs; r1=$r; r=$r2; repo second; sed 's/app\./other./g; s/, *$/,/' $r/repo.json | grep -v system_ | sed 's/other.pub",/other.pub" }/' > $w/x; cp $w/x $r/repo.json
pack $r2 two 9.0 other; index $r2; r=$r1
good "a second source" ./scpt -y source add $url/repo2 $w/other.pub
says "it does not update the first one's app" '^$' sh -c './scpt updates | grep second; echo'
no "nor can it take its name" "installed from test" ./scpt -y install second/two
no "nor sign for it" "not signed" root pack two test $HOME/.cache/software/second/index.json $r2/packs/two.lapp app
echo x > $SW_ROOT/x; cp $w/keep $SW_ROOT/var/lib/pkg/three.lapp; cp $r2/packs/two.lapp $SW_ROOT/var/lib/pkg/one.lapp; $w/fake/enter one /var/lib/pkg/one.lapp
no "an app that pkg installed" "not by the Software Center" ./scpt -y install one
no "and not its to remove" "not installed by" ./scpt remove one
rm $SW_ROOT/var/lib/pkg/one.lapp; $w/fake/enter one

# Apps that came with LeptOS, as boot modules or on the disk.
mkdir -p $SW_ROOT/proc/boot $w/old/packs; pack $w/old came 1.0; pack $w/old stays 1.0; pack $w/old left 1.0; pack $w/old gone 1.0; pack $w/old alien 1.0 next; pack $w/old plain 1.0
mv $w/old/packs/*.lapp $SW_ROOT/proc/boot/; rm $SW_ROOT/proc/boot/left.lapp
python3 - $SW_ROOT/proc/boot/plain.lapp <<'X'
import sys, zipfile
z = zipfile.ZipFile(sys.argv[1]); d = {n: z.read(n) for n in z.namelist() if not n.endswith(".minisig")}; z.close()
with zipfile.ZipFile(sys.argv[1], "w") as z: [z.writestr(n, b) for n, b in d.items()]
X
for x in came stays left gone alien plain; do $w/fake/enter $x /proc/boot/$x.lapp; done
for x in came left alien plain; do pack $r $x 1.1; done; pack $r stays 1.0; index; ./scpt refresh > /dev/null
says "one that came with LeptOS is listed" "came  *1.0  *test  *app" ./scpt list
is "one signed by another is not, nor one without a signature" "$(./scpt list | grep -c -e alien -e plain)" 0
./scpt updates > $w/up.log 2>&1
says "an update for it" "came 1.0 -> 1.1" cat $w/up.log
is "and for it alone" "$(grep -c -e stays -e left -e gone -e alien -e plain $w/up.log)" 0
pack $r2 came 9.0 other; index $r2; ./scpt refresh > /dev/null
no "another source cannot take it" "installed from test" ./scpt -y install second/came
says "nor update it" "came 1.0 -> 1.1" ./scpt updates
no "one signed by another stays" "not by the Software Center" ./scpt -y install alien
no "one without a signature too" "not by the Software Center" ./scpt -y install plain
mkdir -p $r/info; echo '{ "needs_os": "2027.1c" }' > $r/info/came.json; index; ./scpt refresh > /dev/null
says "no word of an update for a newer LeptOS" '^0$' sh -c './scpt updates | grep -c "came 1.0"'
says "nor is it installed" "up to date" ./scpt -y upgrade
no "named, it says why" "needs LeptOS 2027.1c" ./scpt -y upgrade came
rm $r/info/came.json; index; ./scpt refresh > /dev/null
good "the upgrade" ./scpt -y upgrade
here "it is pkg's now" /var/lib/pkg/came.lapp; here "with a record" /var/lib/software/installed/came.json
gone "what was left out does not come" /var/lib/pkg/left.lapp
says "1.1 is listed" "came  *1.1  *test  *app" ./scpt list
good "undo goes back to what came with LeptOS" ./scpt undo came; says "1.0 again" "came  *1.0  *test" ./scpt list
good "one that came with LeptOS goes" ./scpt remove stays; says "it is not listed" '^0$' sh -c './scpt list | grep -c stays'
good "one left out may come" ./scpt -y install left; here "it is there" /var/lib/pkg/left.lapp
for x in came left alien plain stays; do ./scpt remove $x > /dev/null 2>&1; $w/fake/enter $x; rm $r/packs/$x.lapp; done; $w/fake/enter gone; index; ./scpt refresh > /dev/null
no "a path out of the state" "not installed" ./scpt remove ../../etc/passwd
good "remove the second source" ./scpt source remove second
mkdir -p $r/info; echo '{ "needs_os": "2027.1c", "category": "Tools" }' > $r/info/one.json; index; ./scpt refresh > /dev/null
no "an app that needs a newer LeptOS" "needs LeptOS 2027.1c" ./scpt -y install one; rm $r/info/one.json

# Apps for several versions of LeptOS: each LeptOS takes its own.
os() { sed "s/VERSION_ID=.*/VERSION_ID=\"$1\"/" $SW_ROOT/etc/os-release > $SW_ROOT/etc/os && mv $SW_ROOT/etc/os $SW_ROOT/etc/os-release; }
for o in 2027.1:1.0 2027.1c:1.5 2028.1:2.0; do mkdir -p $r/packs/${o%:*}; pack $r dual ${o#*:}; mv $r/packs/dual.lapp $r/packs/${o%:*}/; done
for x in solo last; do pack $r $x 1.0; mv $r/packs/$x.lapp $r/packs/2027.1/; done; echo '{ "last_os": "2027" }' > $r/info/last.json
index; ./scpt refresh > /dev/null
says "on 2027.1 the first" "dual 1.0" ./scpt search dual; says "and only it" '^1$' sh -c './scpt search dual | grep -c test/dual'
good "it comes" ./scpt -y install dual; says "from its folder" "dual  *1.0 " ./scpt list
says "no word of the others" '^0$' sh -c './scpt updates | grep -c dual'
os 2027.1b; says "2027.1b: still the first" "dual 1.0" ./scpt search dual
os 2027.4; says "2027.4: the one from 2027.1c on" "dual 1.0 -> 1.5" ./scpt updates
os 2028.1; good "2028.1: its own" ./scpt -y upgrade dual; says "it is that" "dual  *2.0 " ./scpt list
says "one of 2027 on 2028.1: a warning" "may not run on 2028.1" ./scpt -y install solo
no "not after its last LeptOS" "up to 2027; this is 2028.1" ./scpt -y install last
os 2027.8; good "but on all of that year" ./scpt -y install last
os 2026.1; no "too old for all: the least is named" "needs LeptOS 2027.1;" ./scpt -y install dual
os 2027.1; for x in dual solo last; do ./scpt remove $x > /dev/null; done
mkdir $w/byos; mv $r/packs/202* $w/byos/

# LeptOS itself.
patch() {
    python3 - "$r/patches/$1.lpatch" $2 $3 "$w/$4.key" $5 "$w" <<'P'
import sys, zipfile, hashlib, json, subprocess
out, a, b, key, kind, w = sys.argv[1:]
m = json.dumps({"id": "p" + b, "from": a, "to": b, "kind": kind, "title": "LeptOS " + b, "description": "For " + b, "reboot": kind == "security"}).encode()
sums = ("%s  manifest.json\n" % hashlib.sha256(m).hexdigest()).encode()
open(w + "/SUMS", "wb").write(sums)
subprocess.run(["minisign", "-S", "-s", key, "-m", w + "/SUMS", "-t", "leptos-patch p%s %s %s" % (b, a, b)], check=True, stdout=subprocess.DEVNULL)
z = zipfile.ZipFile(out, "w"); z.writestr("manifest.json", m); z.writestr("SHA256SUMS", sums); z.write(w + "/SUMS.minisig", "SHA256SUMS.minisig"); z.close()
P
}
patch a 2027.1 2027.1a system fix; mkdir -p $r/patches/2027.1a; patch 2027.1a/b 2027.1a 2027.1b system security; patch c 2027.1b 2027.2 system other
patch d 2027.1 2027.2 system other; index; good "refresh" ./scpt refresh
says "a new release, the short way" "2027.1 -> 2027.2" ./scpt updates
good "only the patches" ./scpt -y system --patches
is "a, b, no further" "$(grep VERSION $SW_ROOT/etc/os-release)" 'VERSION_ID="2027.1b"'
says "2027.1b has no newer patch" "no newer patch" ./scpt -y system --patches
no "no way back" "no source has a way" ./scpt -y system 2027.1
no "a patch to another version than the prompt said, at root" "goes to LeptOS 2027.1a" root update 2027.1b test $c/index.json $r/patches/a.lpatch
no "a patch for another version, at root" "is for LeptOS" root update 2027.1a test $c/index.json $r/patches/a.lpatch
says "to the release" "2027.2 now" ./scpt -y system
is "there" "$(grep VERSION $SW_ROOT/etc/os-release)" 'VERSION_ID="2027.2"'

# A new key.
./mkrepo --new-key app $w/next.key $w/next.pub $r > /dev/null 2>&1
pack $r one 2.0 next "$S"; pack $r two 2.0 next; pack $r three 2.0 next; index
no "a new key is not just taken" "new key" ./scpt refresh
good "but on request" ./scpt -y source new-key test
key next > $w/want.key; good "upgrade with it" ./scpt -y upgrade
says "two 2.0" "two  *2.0 " ./scpt list
# A title that wants to be more: a line of its own in the source's .conf.
r3=$w/repo3; mkdir -p $r3; printf '{ "id": "sly", "title": "x\\nsystem_key = %s", "app_key": "%s", "app_pub": "%s" }' "$(key system)" $w/other.key $w/other.pub > $r3/repo.json; index $r3
./scpt -y source add $url/repo3 $w/other.pub > $w/log 2>&1
says "a line break in a title is no line" "^1$" sh -c "grep -c system_key $SW_ROOT/etc/software/sources/sly.conf"
says "and gives no system key" "^0$" sh -c "grep -c '^system_key' $SW_ROOT/etc/software/sources/sly.conf"
printf 'name = sly2\ntitle = x\nsystem_key = %s\nsystem_key = %s\nurl = https://example.org/\ntype = packs\napp_key = %s\n' $(key system) $(key next) $(key other) > $w/twice
no "a line twice, at root" "is there twice" root source-put sly2 $w/twice
sed '/^system_key/d' $w/twice > $w/once; no "another source than the prompt said" "is source sly2, not good" root source-put good $w/once
./scpt source remove sly > /dev/null

# Files as a build gives them, but made by hand: a link that leads out, by way
# of another one that does not.
printf 'name = tool\ntitle = tool\nurl = https://example.org/t.git\ntype = git\non = yes\nbranch = main\n' > $SW_ROOT/etc/software/sources/tool.conf; mkdir $w/outside
python3 - $w/tree $w/outside <<'X'
import sys
d = "share/a/b/c/d/e/f/g/h/i/j/k/l"; n = d.count("/") + 1; b = b"evil"
o = b"software-tree 1\nF 0644 2 lib/x\nx\n" + ("L %s/in\n%slib\n" % (d, "../" * n)).encode()
o += ("L %s/in/out\n%s\n" % (d, "../" * (n + 1) + sys.argv[2][1:])).encode()
open(sys.argv[1], "wb").write(o + ("F 0755 4 %s/in/out/evil\n" % d).encode() + b + b"E\n")
X
no "a file below a link, at root" "is below a link" root tree tool tool 1 $(printf %040d 1) main $w/tree $(sha256sum $w/tree | cut -c1-64)
is "nothing outside" "$(ls $w/outside)" ""; gone "and nothing inside" /usr/local/share/a; rm $SW_ROOT/etc/software/sources/tool.conf

good "off" ./scpt source off test
no "nothing from it then" "no source has it" ./scpt -y install one
good "on" ./scpt source on test

# Git sources.
# Cut off in the middle: a folder that cannot be written to (not as root).
if [ "$(id -u)" != 0 ]; then
pack $r cut 1.0 next "$S" "share/cut/a"; index $r; ./scpt refresh > /dev/null 2>&1
good "one to cut off" ./scpt -y install --local cut
pack $r cut 1.1 next "$S" "share/cut/a share/cut/b"; index $r; ./scpt refresh > /dev/null 2>&1
chmod 500 $SW_ROOT/usr/local/share/cut
no "cut off" "not completely installed" ./scpt -y install --local cut
says "listed so" "cut.*not complete" ./scpt list
gone "no work left behind" /var/lib/software/work
chmod 755 $SW_ROOT/usr/local/share/cut
good "again: whole" ./scpt -y install --local cut
# From an app to files, cut off in the middle.
good "as an app" ./scpt -y install --app cut; mkdir -p $SW_ROOT/usr/local/share/cut; chmod 500 $SW_ROOT/usr/local/share/cut
no "cut off on the way to /usr/local" "not completely installed" ./scpt -y install --local cut
chmod 755 $SW_ROOT/usr/local/share/cut
good "again, and it is whole" ./scpt -y install --local cut; gone "the app is gone" /var/lib/pkg/cut.lapp
says "listed once" "cut  *1.1  *test  */usr/local" ./scpt list
good "an app again" ./scpt -y install --app cut; mkdir -p $SW_ROOT/usr/local/share/cut; chmod 500 $SW_ROOT/usr/local/share/cut
./scpt -y install --local cut > /dev/null 2>&1; chmod 755 $SW_ROOT/usr/local/share/cut
good "cut off, then removed" ./scpt remove cut; gone "the app is gone" /var/lib/pkg/cut.lapp; gone "the files too" /usr/local/bin/cut
good "installed anew" ./scpt -y install --local cut
is "all of it" "$(cat $SW_ROOT/usr/local/share/cut/a $SW_ROOT/usr/local/share/cut/b $SW_ROOT/usr/local/bin/cut)" "share/cut/a of 1.1
share/cut/b of 1.1
cut 1.1"
says "listed as whole" "cut  *1.1  *test" ./scpt list
pack $r cut 1.2 next "$S" "share/cut/c"; index $r; ./scpt refresh > /dev/null 2>&1
chmod 500 $SW_ROOT/usr/local/share/cut; ./scpt -y install --local cut > /dev/null 2>&1; chmod 755 $SW_ROOT/usr/local/share/cut
good "cut off, then removed" ./scpt -y remove cut
gone "nothing of it stays" /usr/local/share/cut; gone "nor its program" /usr/local/bin/cut
fi

# (making the repositories needs more of git than LeptOS's has; scpt does not)
if ! git -c a.b=c --version > /dev/null 2>&1; then echo "SKIP the git sources: this git has no -c"
else
g=$w/gitrepo; mkdir $g; G() { git -C $g -c user.name=T -c user.email=t@example.org -c commit.gpgsign=false "$@" > $w/git.log 2>&1 || { cat $w/git.log; exit 1; }; }
serve() { git -C $g update-server-info; }
printf 'all:\n\techo built > prog\ninstall:\n\tinstall -D prog $(DESTDIR)$(PREFIX)/bin/tool\n\tln -s tool $(DESTDIR)$(PREFIX)/bin/t\n' > $g/Makefile
git init -q -b main $g; G add .; G commit -m first; G tag v1.0; serve
# (over http, the plain way; LeptOS's git speaks the same)
good "a git source" ./scpt -y source add-git tool $url/gitrepo/.git --branch main
good "build" ./scpt -y build tool
is "it is installed" "$(cat $SW_ROOT/usr/local/bin/t)" built
says "listed" "tool.*tool.*/usr/local" ./scpt list
says "nothing new" "installed already" ./scpt -y build tool
sed -i 's/echo built/echo better/' $g/Makefile; G commit -am "make it better"; serve
good "refresh" ./scpt refresh tool
says "a new commit" "new commits: 1 " ./scpt updates
says "its message" "make it better" ./scpt log tool
good "build it" ./scpt -y build tool
is "the new one" "$(cat $SW_ROOT/usr/local/bin/tool)" better
good "undo" ./scpt undo tool; is "the old one" "$(cat $SW_ROOT/usr/local/bin/t)" built
sed -i 's/echo better.*/false/' $g/Makefile; G commit -am broken; serve; ./scpt refresh tool > /dev/null 2>&1
no "a build that fails" "nothing changed" ./scpt -y build tool
is "nothing changed" "$(cat $SW_ROOT/usr/local/bin/tool)" built
printf 'all:\ninstall:\n\tmkdir -p $(DESTDIR)/etc $(DESTDIR)$(PREFIX)/bin; echo x > $(DESTDIR)/etc/x; echo x > $(DESTDIR)$(PREFIX)/bin/tool\n' > $g/Makefile
G commit -am outside; serve; ./scpt refresh tool > /dev/null 2>&1; no "files outside" "outside of" ./scpt -y build tool
printf 'all:\ninstall:\n\tmkdir -p $(DESTDIR)$(PREFIX)/bin; ln -s ../../../etc/passwd $(DESTDIR)$(PREFIX)/bin/tool\n' > $g/Makefile
G commit -am link; serve; ./scpt refresh tool > /dev/null 2>&1; no "a link outside" "leads out of" ./scpt -y build tool
G reset --hard v1.0; echo > $g/new; G add .; G commit -m "another history"; serve; ./scpt refresh tool > /dev/null 2>&1
G tag -f v0; good "same history is fine" ./scpt -y build tool
G checkout --orphan fresh; G commit -m "rewritten"; G branch -M main; serve; ./scpt refresh tool > /dev/null 2>&1
no "a rewritten branch" "rewritten" ./scpt -y build tool
good "remove" ./scpt remove tool; gone "gone" /usr/local/bin/tool
G tag v1.9; G tag v1.10; serve
good "by tag pattern" ./scpt -y source add-git tags $url/gitrepo/.git --tags 'v*'
says "the newest tag" "Tag v1.10" ./scpt log tags
good "a fixed tag" ./scpt -y source add-git fixed $url/gitrepo/.git --tag v1.9
good "build it" ./scpt -y build fixed
echo 2 > $g/new; G add .; G commit -m moved; G tag -f v1.9; serve; ./scpt refresh fixed > /dev/null 2>&1
no "a moved tag" "moved" ./scpt -y build fixed
# Before a release.
g=$w/prerepo; cp -r $w/gitrepo $g; for t in v2.0-beta v2.0-rc1 v2.0-rc2 v2.0; do G tag $t; done; serve
good "tags with candidates" ./scpt -y source add-git pre $url/prerepo/.git --tags 'v*'; says "the release is the newest" "Tag v2.0," ./scpt log pre
G tag -d v2.0; serve; rm -rf $HOME/.cache/software/pre/git; ./scpt refresh pre > /dev/null; says "without it, the last candidate" "Tag v2.0-rc2," ./scpt log pre
./scpt source remove pre > /dev/null
# A build that leaves a pack, with more files than path() has buffers.
g=$w/packrepo; mkdir -p $g/packs; x=; for i in $(seq 40); do x="$x share/many/f$i"; done
pack $g many 1.0 app '' "$x"; echo '{ "format": 1, "gives": "pack", "build": ["true"], "pack": "packs/many.lapp" }' > $g/leptos.json
git init -q -b main $g; G add .; G commit -m first; serve
good "a git source with a pack" ./scpt -y source add-git many $url/packrepo/.git --branch main
says "build: all its files" "installs 41 files" ./scpt -y build many
is "the last one" "$(cat $SW_ROOT/usr/local/share/many/f40)" "share/many/f40 of 1.0"
echo no > $g/packs/many.lapp; G commit -am damaged; serve; ./scpt refresh many > /dev/null 2>&1
no "a damaged pack" "no pack that can be read" ./scpt -y build many
./scpt -y remove many > /dev/null 2>&1; pack $g many 1.0 app '' "$x"; G commit -am good; G tag -a v0.1 -m one; serve
good "a source of tags" ./scpt -y source add-git rel $url/packrepo/.git --tags 'v*'; good "build 0.1" ./scpt -y build rel
G commit --allow-empty -m newer; G tag -a v0.2 -m two; serve; good "refresh it" ./scpt refresh rel
says "versions, not commits" "rel 0.1 -> 0.2: v0.2" ./scpt updates
says "for the window too" "^git	rel	0.1	0.2	" ./scpt --plain updates
good "build 0.2" ./scpt -y build rel; says "nothing more" '^$' sh -c './scpt updates | grep rel; echo'
g=$w/gitrepo
if command -v ssh-keygen > /dev/null; then
ssh-keygen -q -t ed25519 -N '' -C '' -f $w/ssh; ssh-keygen -q -t ed25519 -N '' -C '' -f $w/ssh2
good "with an SSH key" ./scpt -y source add-git signed $url/gitrepo/.git --branch main --ssh-key $w/ssh.pub
no "not signed" "is not signed" ./scpt -y build signed
s() { G -c gpg.format=ssh -c user.signingkey=$1 -c commit.gpgsign=true commit --allow-empty -S -m "signed"; serve; ./scpt refresh signed > /dev/null 2>&1; }
s $w/ssh2.pub; no "signed by another" "is not signed" ./scpt -y build signed
./scpt remove fixed > /dev/null 2>&1; s $w/ssh.pub; good "signed" ./scpt -y build signed
fi
fi

# When software-check looks: by the word in its file. 1798416000 is Monday, 28 December 2026, 0:00 UTC.
if [ -x ./software-check ]; then
m=1798416000; export TZ=UTC0
due() { is "$1" "$(./software-check $w/when $3 $4)" "$2"; }
rm -f $w/when; due "no file: never" no $m 0
echo never > $w/when; due "never" no $m 0
echo weekly > $w/when; due "an unknown word: never" no $m 0
: > $w/when; due "an empty file: never" no $m 0
echo daily > $w/when; due "daily, the first time" yes $m 0
due "daily, an hour later" no $((m + 3600)) $m; due "daily, the next day" yes $((m + 86400)) $m
due "daily, last time lies ahead" yes $m $((m + 9999999))
echo monday > $w/when; due "Mondays, on Monday" yes $((m + 60)) $((m - 60)); due "Mondays, once" no $((m + 80000)) $((m + 60))
due "Mondays, on Sunday" no $((m + 604799)) $((m + 60)); due "Mondays, the next Monday" yes $((m + 604800)) $((m + 60))
due "Mondays, off on Monday: on Wednesday" yes $((m + 200000)) $((m - 60))
fi
# It tells of something new once; and offline is not "looked".
if [ -x ./software-check ]; then
printf '#!/bin/sh\necho "$*" >> $SW_ROOT/told\n' > $w/fake/notify; chmod 755 $w/fake/notify
./scpt -y install two > /dev/null 2>&1; pack $r two 2.1 next; index
says "it looks" "^looked" ./software-check look; says "and tells" "apps: 1" cat $SW_ROOT/told
./software-check look > /dev/null; is "once" "$(grep -c apps: $SW_ROOT/told)" 1
kill $server; wait $server 2>/dev/null; says "offline" "^offline" ./software-check look
fi
echo "scpt: $fails failed"; [ $fails = 0 ]
