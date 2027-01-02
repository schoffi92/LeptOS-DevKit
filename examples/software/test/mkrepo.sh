#!/bin/sh
# mkrepo.sh - tests mkrepo.  sh test/mkrepo.sh [folder of the devkit's bin/]
# Needs mkrepo built here, minisign on PATH, and mkpack.
bin=$(cd "${1:-../../bin}" && pwd); here=$(pwd); w=/tmp/mkrepo-test-$$; mkdir $w || exit 1
fails=0
ok() { echo "PASS $1"; }
bad() { echo "FAIL $1"; fails=$((fails + 1)); sed 's/^/     /' $w/log; }
good() { what=$1; shift; if "$@" > $w/log 2>&1; then ok "$what"; else bad "$what"; fi; }
no() { what=$1; text=$2; shift 2; if "$@" > $w/log 2>&1; then bad "$what (accepted)"; elif grep -q "$text" $w/log; then ok "$what"; else bad "$what"; fi; }
has() { if grep -q "$2" "$r/index.json"; then ok "$1"; else cp $r/index.json $w/log; bad "$1"; fi; }

for k in app system other next; do minisign -G -W -s $w/$k.key -p $w/$k.pub > /dev/null 2>\&1 || exit 1; done
r=$w/repo; mkdir -p $r/packs $r/patches $r/info $r/pics
repo() { cat > $r/repo.json <<X
{ "id": "test", "title": "Test apps", "days": 30, "app_key": "$w/app.key", "app_pub": "$w/app.pub",
  "system_key": "$w/system.key", "system_pub": "$w/system.pub"$1 }
X
}
repo
# pack FILE NAME VERSION KEY [more manifest]
pack() {
    cat > $w/m.json <<X
{ "format": 1, "name": "$2", "version": "$3", "type": "native-app", "title": "The $2", "description": "An app.",
  "entry": { "exec": "bin/$2", "args": [] }, "files": [ { "path": "bin/$2", "mode": "0755", "uid": 0, "gid": 0 } ],
  "permissions": [], "needs": [ "libz.so.1" ]$5 }
X
    echo "$2 $3" > $w/prog
    PACK_KEY=$4 $bin/mkpack $r/packs/$1 $w/m.json bin/$2=$w/prog > $w/log 2>&1 || { cat $w/log; exit 1; }
}
pack one.lapp one 1.0 $w/app.key ', "system": true'
pack two.lapp two 2.1a $w/app.key
printf 'a picture' > $r/pics/one.png
echo '{ "category": "Games", "changes": "New.", "icon": "pics/one.png", "screenshots": [ "pics/one.png" ] }' > $r/info/one.json
good "an index is made" ./mkrepo $r
good "signed with the app key" minisign -Vm $r/index.json -p $w/app.pub
no "not with the system key" "" minisign -Vm $r/index.json -p $w/system.pub
has "system flag" '"system":	true'
has "category" Games
has "needs" libz.so.1
has "hash of the pack" $(sha256sum $r/packs/two.lapp | cut -c1-64)
has "hash of the picture" $(sha256sum $r/pics/one.png | cut -c1-64)
s1=$(sed -n 's/.*"serial":[^0-9]*//p' $r/index.json); ./mkrepo $r >/dev/null; s2=$(sed -n 's/.*"serial":[^0-9]*//p' $r/index.json)
if [ "${s2%,}" -gt "${s1%,}" ]; then ok "the serial rises"; else bad "the serial rises: $s1 $s2"; fi

pack bad.lapp bad 1.0 $w/other.key; no "another key's pack" "not signed with this" ./mkrepo $r
pack bad.lapp bad 1.0 $w/system.key; no "the system key's pack" "not signed with this" ./mkrepo $r
pack bad.lapp bad 1.0 ""; no "an unsigned pack" "is not signed" ./mkrepo $r
pack bad.lapp one 0.9 $w/app.key; no "a second version" "second pack" ./mkrepo $r
echo rubbish > $r/packs/bad.lapp; no "a file that is no pack" "no app pack" ./mkrepo $r
rm $r/packs/bad.lapp
echo '{ "icon": "../../etc/passwd" }' > $r/info/two.json; no "a picture outside" "no path" ./mkrepo $r
echo '{ "needs_os": "new" }' > $r/info/two.json; no "no version of LeptOS" "no version of LeptOS" ./mkrepo $r
echo '{ "icon": "pics/none.png" }' > $r/info/two.json; no "a missing picture" "none.png" ./mkrepo $r
rm $r/info/two.json
repo ', "needs_os": "2027.1"'; echo '{ "needs_os": "2027.1c" }' > $r/info/two.json; good "a source for LeptOS 2027.1" ./mkrepo $r
has "the source's oldest LeptOS" '"needs_os":	"2027.1"'; has "an app's own" '"needs_os":	"2027.1c"'
rm $r/info/two.json; repo
good "the old index is untouched by all that" minisign -Vm $r/index.json -p $w/app.pub

# patch FILE FROM TO KEY KIND: a small .lpatch, by the tools a system patch is made with
if command -v python3 >/dev/null; then
patch() {
    python3 - "$r/patches/$1" $2 $3 "$4" $5 "$w" <<'P'
import sys, zipfile, hashlib, json, subprocess
out, a, b, key, kind, w = sys.argv[1:]
m = json.dumps({"id": "p-%s-%s" % (a, b), "from": a, "to": b, "kind": kind, "title": "LeptOS " + b, "reboot": True}).encode()
sums = ("%s  manifest.json\n" % hashlib.sha256(m).hexdigest()).encode()
open(w + "/SUMS", "wb").write(sums)
subprocess.run(["minisign", "-S", "-s", key, "-m", w + "/SUMS", "-t", "leptos-patch p-%s-%s %s %s" % (a, b, a, b)], check=True, stdout=subprocess.DEVNULL)
z = zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED)
z.writestr("manifest.json", m); z.writestr("SHA256SUMS", sums); z.write(w + "/SUMS.minisig", "SHA256SUMS.minisig"); z.close()
P
}
patch a.lpatch 2027.1 2027.1a $w/system.key security
mkdir $r/patches/2027.1a; patch 2027.1a/b.lpatch 2027.1a 2027.2 $w/system.key other
good "patches" ./mkrepo $r
has "one in the folder of its version" '"file":	"patches/2027.1a/b.lpatch"'
has "their kind" '"kind":	"security"'
./mkrepo $r > $w/log 2>&1; if grep -q "no patch leads" $w/log; then bad "no warning when every way leads on"; else ok "no warning when every way leads on"; fi
patch c.lpatch 2027.1a 2027.1b $w/system.key fix
./mkrepo $r > $w/log 2>&1; if grep -q "2027.1b: warning: no patch leads on" $w/log; then ok "a dead end is told"; else bad "a dead end is told"; fi
patch c.lpatch 2027.1 2027.1a $w/system.key fix; no "two patches for one step" "second patch" ./mkrepo $r
patch c.lpatch 2027.2 2027.1 $w/system.key fix; no "a patch backwards" "back to" ./mkrepo $r
was=$r; r=$w/wrong; mkdir -p $r/packs $r/patches/2027.1; repo; patch 2027.1/d.lpatch 2027.2 2027.3 $w/system.key fix
no "a patch in another version's folder" "belongs in patches/2027.2" ./mkrepo $r; r=$was
patch c.lpatch 2027.2 2027.3 $w/app.key fix; no "a patch signed with the app key" "not signed with this" ./mkrepo $r
rm $r/patches/c.lpatch
fi

# By the version of LeptOS: each case in a source of its own.
was=$r
source_for() { r=$w/$1; mkdir -p $r/packs/2027.1 $r/packs/2028.1 $r/info/2028.1; repo "$2"; pack 2027.1/four.lapp four 1.0 $w/app.key; pack 2028.1/four.lapp four 2.0 $w/app.key; }
source_for years
echo '{ "last_os": "2027", "category": "Old" }' > $r/info/four.json; echo '{ "category": "New" }' > $r/info/2028.1/four.json
good "an app for two versions of LeptOS" ./mkrepo $r
has "the one in its folder" '"file":	"packs/2028.1/four.lapp"'; has "the other too" '"file":	"packs/2027.1/four.lapp"'
has "the folder says what it needs" '"needs_os":	"2028.1"'; has "its last LeptOS" '"last_os":	"2027"'; has "what is said of one alone" '"category":	"New"'
pack 2028.1/more.lapp four 2.1 $w/app.key; no "twice for one version" "second pack" ./mkrepo $r
source_for differ; echo '{ "needs_os": "2027.2" }' > $r/info/2028.1/four.json; no "the folder and info/ differ" "but the pack is in" ./mkrepo $r
echo '{ "last_os": "x" }' > $r/info/2028.1/four.json; no "no last version" "last_os is no version" ./mkrepo $r
source_for apart ', "packs_url": "https://example.org/x/"'; no "one name for two files elsewhere" "needs its own" ./mkrepo $r
source_for odd; mkdir $r/packs/old; no "a folder that is no version" "the folder is no version" ./mkrepo $r
r=$was

good "a new app key" ./mkrepo --new-key app $w/next.key $w/next.pub $r
good "its notice is signed with the old one" minisign -Vm $r/app-key.new -p $w/app.pub
no "the packs still have the old key" "not signed with this" ./mkrepo $r
pack one.lapp one 1.1 $w/next.key; pack two.lapp two 2.2 $w/next.key
good "signed again, it works" ./mkrepo $r
good "with the new key" minisign -Vm $r/index.json -p $w/next.pub
repo ', "packs_url": "http://example.org/"'; no "packs over plain http" "https" ./mkrepo $r
repo | true; sed "s|$w/system.pub|$w/app.pub|" $r/repo.json > $w/x; sed 's|, "packs_url.*"||' $w/x > $r/repo.json; no "one key for both" "keys of their own" ./mkrepo $r
rm -rf $w
echo "mkrepo: $fails failed"; [ $fails = 0 ]
