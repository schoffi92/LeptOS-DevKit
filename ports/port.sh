# port.sh - what the build.sh of some ports of C and C++ programs share
# (ports/ninja, nasm, xz, 7zip, vim). It is sourced, with set -e, and these set:
#
#   HERE     the port's folder        NAME     the pack's name
#   URL      the source, a .tar       SHA256   of it
#   STRIP    how many folders its names begin with (default 1)
#   CLANG    1: with clang and its libc++ (ports/clang)
#
# and build(), which runs in a folder of its own, $T, and leaves in $T/pack
# what goes into the pack. There:
#
#   $T/src   the source, patched      $T/dk    the devkit, on a fast disk
#   $X       configure's --host and --build
#   $ND      flags: the compiler is Linux's and says so, the system is not
#   log NAME COMMAND...   runs it, its output to build/NAME.log
#
#   port_main "$@"      ./build.sh            fetch, patch, build: the pack
#                       ./build.sh clean      remove what it made
#                       ./build.sh source D   only the source, patched, to D
DK=$(cd "${HERE:?}/../.." && pwd)
. "$DK/ports/deps.sh"
SRC=$HERE/upstream
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
JOBS=${JOBS:-6}
X="--host=x86_64-leptos-linux-gnu --build=x86_64-pc-linux-gnu"
ND="-U__linux__ -Ulinux -U__gnu_linux__"

log() {
    _log=$HERE/build/$1.log; shift
    "$@" > "$_log" 2>&1 && return
    grep -aE 'error|undefined|Error' "$_log" | head -20 >&2
    echo "failed: $_log" >&2
    exit 1
}

port_source() {     # DIR
    if ! echo "$SHA256  $SRC/source.tar" | sha256sum -c --status 2> /dev/null; then
        mkdir -p "$SRC"
        fetch "$URL" "$SHA256" "$SRC/source.tar"
    fi
    mkdir -p "$1"
    tar -xf "$SRC/source.tar" -C "$1" --strip-components="${STRIP:-1}"
    chmod -R u+w "$1"
    # One kind of line ends, for the patch (7-Zip's source has both).
    { grep -rlIZ "$(printf '\r')\$" "$1" || true; } | xargs -0r sed -i 's/\r$//'
    [ ! -f "$HERE/leptos.patch" ] || (cd "$1" && git init -q && git apply "$HERE/leptos.patch" && rm -rf .git)
}

port_main() {
    if [ "$1" = clean ]; then
        rm -rf "${HERE:?}/upstream" "${HERE:?}/build" "${HERE:?}/${NAME:?}.lapp"
        return
    fi
    [ -z "$CLANG" ] || [ "$1" = source ] || need_port clang clang/leptos/lib/libc++.a
    # On the system's own disk: a Windows drive is slow in WSL.
    T=$(mktemp -d)
    trap 'rm -rf "${T:?}"' EXIT
    if [ "$1" = source ]; then port_source "$2"; return; fi
    port_source "$T/src"
    mkdir "$T/dk" "$T/pack"
    (cd "$DK" && tar -cf - bin include cmake lib/pkgconfig lib/*.so* $(ls lib/*.a lib/*.o 2>/dev/null) $([ -z "$CLANG" ] || echo clang)) \
        | tar -xf - -C "$T/dk"
    rm -rf "$HERE/build"; mkdir -p "$HERE/build"
    (cd "$T" && build)
    (cd "$T/pack" && find . -type f | sed 's|^\./||' | LC_ALL=C sort) > "$T/list"
    cp -r "$T/pack/." "$HERE/build/"
    set --
    while read -r f; do set -- "$@" "$f=$T/pack/$f"; done < "$T/list"
    if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
    cd "$HERE"
    PACK_KEY=$KEY "$DK/bin/mkpack" "$NAME.lapp" manifest.json "$@"
    if [ -n "$KEY" ]; then echo "$NAME.lapp: signed with $KEY"
    else echo "$NAME.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
    fi
}
