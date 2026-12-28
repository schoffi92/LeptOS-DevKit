#!/bin/sh
# build-leptos.sh - rsync.lapp, built on LeptOS itself (build.sh is for Linux
# and WSL, and says what the options are for). Run by LeptOS's devkit, with
# rsync's source unpacked in upstream/ and patched (ports/README.md).
# config-leptos.h is configure's config.h (ports/mk-leptos.sh); the other
# generated files are made here, by rsync's own awk scripts.
set -e
. ../leptos.sh
rm -rf build pack rsync.lapp
mkdir -p build/gen pack
check_leptos_cc

cp config-leptos.h build/gen/config.h
: > build/gen/git-version.h
echo '#define EXTRA_ROUNDING 1' > build/gen/rounding.h
U=$PWD/upstream
(
    cd build/gen
    for h in default-cvsignore.h default-dont-compress.h; do
        awk -f "$U/define-from-md.awk" -v hfile=$h "$U/rsync.1.md"
    done
    for h in help-rsync.h help-rsyncd.h; do
        awk -f "$U/help-from-md.awk" -v hfile=$h "$U/rsync.1.md"
    done
    awk -f "$U/daemon-parm.awk" "$U/daemon-parm.txt"
    # mkproto.awk reads all sources: more than a command line takes.
    cat "$U"/*.c "$U/lib/compat.c" daemon-parm.h > all.c
    awk -f "$U/mkproto.awk" all.c
    rm all.c
)

for f in flist rsync generator receiver cleanup sender exclude util1 util2 checksum \
         match syscall log backup delete main options io compat hlink token uidlist \
         socket hashtable usage fileio batch clientname chmod acls xattrs progress \
         pipe niceness params loadparm clientserver access connection authenticate; do
    echo "upstream/$f.c"
done > build/rsync.list
echo leptos.c >> build/rsync.list
for f in lib/wildmatch lib/compat lib/snprintf lib/mdfour lib/md5 lib/permstring \
         lib/pool_alloc lib/sysacls lib/sysxattrs lib/acl \
         zlib/deflate zlib/inffast zlib/inflate zlib/inftrees zlib/trees zlib/zutil \
         zlib/adler32 zlib/compress zlib/crc32 \
         popt/popt popt/poptconfig popt/popthelp popt/poptparse popt/poptint; do
    echo "upstream/$f.c"
done > build/lib.list

set -- -O2 -w -DHAVE_CONFIG_H -DRSYNC_LEPTOS -I"$PWD/build/gen" -I"$U" -I"$U/popt" -I"$U/zlib" -I"$PWD/compat"
compile rsync build/rsync.list "$@"
compile lib build/lib.list "$@"         # apart: lib/compat.c is another compat.c
archive librsync.a rsync
archive liblib.a lib
leptos-cc -o build/rsync-program build/rsync/main.o build/rsync/leptos.o build/librsync.a build/liblib.a

strip -o pack/rsync build/rsync-program
mkpack rsync.lapp manifest.json bin/rsync=pack/rsync share/doc/rsync/LICENSE=LICENSE
rm -rf pack
