# deps.sh - what the ports' build.sh scripts share about what they fetch and
# what they build on. It is sourced, with set -e, and $DK is the devkit.
#
# A port's results (a static library, a toolchain) fit one LeptOS C library
# and one state of the port's own files. port_made writes down which; the
# ports that use them ask with use_port, which builds them again first when
# either has changed: an old one would link, and then not work.

# fetch URL SHA256 FILE: download, and check that it is what it was when the
# port was made.
fetch() {
    curl -fsSL --retry 2 -o "$3" "$1"
    echo "$2  $3" | sha256sum -c --quiet - || {
        rm -f "$3"; echo "$1 is not the file this port was made for" >&2; exit 1; }
}

# fetch_tar URL SHA256 FOLDER [tar's arguments]: and unpack it there.
fetch_tar() {
    _url=$1 _sum=$2 _to=$3; shift 3
    _tar=$(mktemp)
    (fetch "$_url" "$_sum" "$_tar") || { rm -f "$_tar"; exit 1; }
    tar -xf "$_tar" -C "$_to" "$@" || { rm -f "$_tar"; exit 1; }
    rm -f "$_tar"
}

# fetch_git URL TAG COMMIT FOLDER: a tag can be moved, a commit cannot.
fetch_git() {
    rm -rf "$4.new"
    git -c advice.detachedHead=false -c core.autocrlf=false clone -q --depth 1 --branch "$2" "$1" "$4.new"
    [ "$(git -C "$4.new" rev-parse HEAD)" = "$3" ] || {
        rm -rf "$4.new"; echo "$1: $2 is not the commit this port was made for" >&2; exit 1; }
    git -C "$4.new" config core.autocrlf false
    mv "$4.new" "$4"
}

# port_id PORT: what its results depend on. (Go has nothing of the devkit's.)
port_id() {
    {
        case $1 in go) ;; *) cat "$DK/lib/libc.so" "$DK/bin/leptos-cc" "$DK/bin/leptos-c++" ;; esac
        cd "$DK/ports/$1"
        find build.sh leptos.patch $(ls -d files support leptos.c leptos-libc.c 2>/dev/null) -type f \
            | LC_ALL=C sort | while read -r f; do echo "$f"; cat "$f"; done
    } | sha256sum | cut -c1-16
}

# fresh PORT FOLDER: a build folder made for another LeptOS, or another state
# of the port, is emptied: what configure and CMake found then, and the
# objects with the old structures, would be used again.
fresh() {
    _id=$(port_id "$1")
    if [ -d "$2" ] && [ "$(cat "$2/.made-for" 2>/dev/null)" != "$_id" ]; then
        echo "ports/$1: building all of it again (LeptOS or the port has changed)"
        rm -rf "${2:?}"
    fi
    mkdir -p "$2"
    echo "$_id" > "$2/.made-for"
}

# port_made PORT: its results are complete.
port_made() { port_id "$1" > "$DK/ports/$1/.made-for"; }

# port_ready PORT FILE: is FILE (from the devkit's folder) there, and right?
port_ready() {
    [ -e "$DK/$2" ] && [ "$(cat "$DK/ports/$1/.made-for" 2>/dev/null)" = "$(port_id "$1")" ]
}

# use_port PORT FILE: FILE is there and right; the port is built if not.
use_port() {
    port_ready "$1" "$2" && return
    echo "building ports/$1 first"
    (unset BUILD WORK CC CXX CFLAGS CXXFLAGS LDFLAGS LIBS; "$DK/ports/$1/build.sh")
    port_ready "$1" "$2" || { echo "ports/$1/build.sh left no $2" >&2; exit 1; }
}

# need_port PORT FILE [ARGUMENT]: the same for what takes long to build, or
# has settings of its own (WORK): it is asked for, not done.
need_port() {
    port_ready "$1" "$2" && return
    echo "$2 is missing, or made for another LeptOS: run ports/$1/build.sh${3:+ $3} first" >&2
    exit 1
}
