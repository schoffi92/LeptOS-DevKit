# port.sh - what the build.sh of a port of a Rust program shares (ports/ripgrep,
# ports/fd). It is sourced, with set -e, and these set:
#
#   HERE      the port's folder       PROGRAM   the program's name
#   URL       the source, a .tar.gz   SHA256    of it
#   FEATURES  cargo's arguments that choose them
#   PROFILE   cargo's profile
#
#   port_main "$@"      ./build.sh            fetch, patch, build: the pack
#                       ./build.sh clean      remove what it made
#                       ./build.sh source D   only D/src and D/crates (tests)
DK=$(cd "${HERE:?}/../.." && pwd)
. "$DK/ports/deps.sh"
RUST=$DK/ports/rust
NAME=$(basename "$HERE")
SRC=$HERE/upstream
PACK_KEY=${PACK_KEY:-$HOME/.config/leptos/pack.key}
JOBS=${JOBS:-6}

port_source() {     # DIR
    if [ ! -d "$SRC/.git" ]; then
        mkdir -p "$SRC"
        find "${SRC:?}" -mindepth 1 -delete
        curl -fsSL -o "$T/source.tar.gz" "$URL"
        echo "$SHA256  $T/source.tar.gz" | sha256sum -c --quiet
        tar -xzf "$T/source.tar.gz" -C "$SRC" --strip-components=1
        git -C "$SRC" init -q
        git -C "$SRC" config core.autocrlf false
        git -C "$SRC" add -A -f
        git -C "$SRC" -c user.name=build -c user.email=build@localhost commit -q -m pristine
    fi
    mkdir -p "$1/src"
    git -C "$SRC" archive HEAD | tar -xf - -C "$1/src"
    (cd "$1/src" && git init -q && git apply "$HERE/leptos.patch" && rm -rf .git)
    python3 "$RUST/leptos-crates" patch "$1/src/Cargo.lock" "$1/crates"
    (cd "$1/src" && sh "$RUST/leptos-cargo" --config "$1/crates/config.toml" update --quiet \
        -p libc --precise "$(sed -n 's/^version = "\(.*\)"/\1/p' "$RUST/dist/libc/Cargo.toml" | head -1)")
}

port_main() {
    if [ "$1" = clean ]; then
        rm -rf "${HERE:?}/upstream" "${HERE:?}/build" "${HERE:?}/${NAME:?}.lapp"
        return
    fi
    need_port rust ports/rust/dist/bin/rustc
    # On the system's own disk: a Windows drive is slow in WSL.
    T=$(mktemp -d)
    trap 'rm -rf "${T:?}"' EXIT
    if [ "$1" = source ]; then port_source "$2"; return; fi
    port_source "$T"
    cd "$T/src"
    # Messages of panics name source files: not where they are on this machine.
    export CARGO_TARGET_X86_64_UNKNOWN_LEPTOS_RUSTFLAGS="--remap-path-prefix=${CARGO_HOME:-$HOME/.cargo}=/cargo --remap-path-prefix=$T=/build --remap-path-prefix=$RUST=/rust"
    sh "$RUST/leptos-cargo" --config "$T/crates/config.toml" build -j "$JOBS" --quiet \
        --profile "$PROFILE" $FEATURES
    mkdir -p "$HERE/build"
    strip -o "$HERE/build/$PROGRAM" "target/x86_64-unknown-leptos/$PROFILE/$PROGRAM"
    python3 "$RUST/leptos-crates" licenses "$T/src" "$T/crates/config.toml" $FEATURES \
        > "$HERE/build/LICENSE-THIRD-PARTY"
    if [ -f "$PACK_KEY" ]; then KEY=$PACK_KEY; else KEY=; fi
    cd "$HERE"
    PACK_KEY=$KEY "$DK/bin/mkpack" "$NAME.lapp" manifest.json "bin/$PROGRAM=build/$PROGRAM" \
        "share/doc/$NAME/LICENSE=LICENSE" "share/doc/$NAME/LICENSE-THIRD-PARTY=build/LICENSE-THIRD-PARTY"
    if [ -n "$KEY" ]; then echo "$NAME.lapp: signed with $KEY"
    else echo "$NAME.lapp: NOT signed (no $PACK_KEY): pkg install --allow-untrusted"
    fi
}
