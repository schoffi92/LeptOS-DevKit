#!/bin/sh
# build-leptos.sh - dropbear.lapp, built on LeptOS itself (build.sh is for
# Linux and WSL, and says what the options are for). Run by LeptOS's devkit,
# with Dropbear's source unpacked in upstream/ and patched (ports/README.md).
# config-leptos.h is configure's config.h (ports/mk-leptos.sh).
set -e
. ../leptos.sh
rm -rf build pack dropbear.lapp
mkdir -p build/gen pack
check_leptos_cc
U=$PWD/upstream

cp config-leptos.h build/gen/config.h
cp localoptions.h build/gen/
sh upstream/src/ifndef_wrapper.sh < upstream/src/default_options.h > build/gen/default_options_guard.h

# ---- The crypto libraries: of LibTomCrypt only what Dropbear calls -------------
for f in ciphers/aes/aes stream/chacha/chacha_crypt stream/chacha/chacha_ivctr64 \
         stream/chacha/chacha_keystream stream/chacha/chacha_setup hashes/helper/hash_memory \
         hashes/sha2/sha256 hashes/sha2/sha384 hashes/sha2/sha512 mac/hmac/hmac_done \
         mac/hmac/hmac_init mac/hmac/hmac_process mac/poly1305/poly1305 math/ltm_desc \
         math/multi misc/base64/base64_decode misc/base64/base64_encode misc/zeromem \
         modes/ctr/ctr_decrypt modes/ctr/ctr_encrypt modes/ctr/ctr_start; do
    echo "upstream/libtomcrypt/src/$f.c"
done > build/tomcrypt.list
for f in argchk cipher_descriptor cipher_is_valid find_cipher find_hash hash_descriptor \
         hash_is_valid ltc_mp_descriptor prng_descriptor prng_is_valid register_cipher \
         register_hash register_prng; do
    echo "upstream/libtomcrypt/src/misc/crypt/crypt_$f.c"
done >> build/tomcrypt.list
for f in ecc ecc_ansi_x963_export ecc_free ecc_make_key ltc_ecc_is_valid_idx ltc_ecc_map \
         ltc_ecc_mul2add ltc_ecc_mulmod_timing ltc_ecc_points ltc_ecc_projective_add_point \
         ltc_ecc_projective_dbl_point; do
    echo "upstream/libtomcrypt/src/pk/ecc/$f.c"
done >> build/tomcrypt.list
for f in upstream/libtommath/bn_*.c; do echo "$f"; done > build/tommath.list

set -- -O2 -w -DLOCALOPTIONS_H_EXISTS -DDROPBEAR_SERVER -DDROPBEAR_CLIENT -DPROGRESS_METER \
    -I"$PWD/build/gen" -I"$U/src" -I"$U/libtomcrypt/src/headers" -I"$U/libtommath" -I"$PWD/compat"
compile tommath build/tommath.list "$@"
archive libtommath.a tommath
compile tomcrypt build/tomcrypt.list -DLTC_SOURCE "$@"
archive libtomcrypt.a tomcrypt

# ---- Dropbear ------------------------------------------------------------------
for f in upstream/src/*.c; do
    case ${f##*/} in
    dbmulti.c|scp.c|scpmisc.c|progressmeter.c) ;;
    *) echo "$f" ;;
    esac
done > build/dropbear.list
echo leptos.c >> build/dropbear.list
compile dropbear build/dropbear.list "$@"
for f in scp scpmisc progressmeter; do echo "upstream/src/$f.c"; done > build/scp.list
compile scp build/scp.list "$@"

# Each program is its main() and what that needs of the rest.
M=build/dropbear
mkdir build/mains
for p in svr-main cli-main dropbearkey dropbearconvert; do
    mv $M/$p.o build/mains/
    grep -v "/$p.c\$" $M/list > $M/list.new
    mv $M/list.new $M/list
done
archive libdropbear.a dropbear
LIBS="$M/leptos.o build/libdropbear.a build/libtomcrypt.a build/libtommath.a"
leptos-cc -o build/dropbear-server build/mains/svr-main.o $LIBS
leptos-cc -o build/dbclient build/mains/cli-main.o $LIBS
leptos-cc -o build/dropbearkey build/mains/dropbearkey.o $LIBS
leptos-cc -o build/dropbearconvert build/mains/dropbearconvert.o $LIBS
leptos-cc -o build/scp-program build/scp/scp.o build/scp/scpmisc.o build/scp/progressmeter.o \
    $M/atomicio.o $M/compat.o $M/dbctype.o $M/leptos.o

strip -o pack/dropbear build/dropbear-server
strip -o pack/dbclient build/dbclient
strip -o pack/dropbearkey build/dropbearkey
strip -o pack/dropbearconvert build/dropbearconvert
strip -o pack/scp build/scp-program
mkpack dropbear.lapp manifest.json bin/dropbear=pack/dropbear bin/dbclient=pack/dbclient \
    bin/dropbearkey=pack/dropbearkey bin/dropbearconvert=pack/dropbearconvert bin/scp=pack/scp \
    share/doc/dropbear/LICENSE=upstream/LICENSE
rm -rf pack
