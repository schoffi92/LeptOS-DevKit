# leptos.sh - for the ports' build-leptos.sh, which read it with ". ../leptos.sh":
# compiling many files on LeptOS itself.
#
# A command there takes at most 64 words, so lists of files go through files
# (leptos-cc and ar read "@file"). Every file is compiled by a tcc of its own;
# four at a time.

# compile DIR LIST [option...]: every source file named in LIST (paths from
# here, one a line) into build/DIR/<name>.o. The folders in the options must be
# absolute. No two files of a LIST may have the same name.
compile() {
    _dir=$PWD/build/$1
    _list=$2
    shift 2
    mkdir -p "$_dir"
    sed "s|^|$PWD/|" "$_list" > "$_dir/list"
    _jobs=
    for _n in 0 1 2 3; do
        awk "NR % 4 == $_n" "$_dir/list" > "$_dir/list.$_n"
        if [ -s "$_dir/list.$_n" ]; then
            (cd "$_dir" && leptos-cc "$@" -c "@list.$_n") &
            _jobs="$_jobs $!"
        fi
    done
    for _j in $_jobs; do
        wait $_j || { echo "build-leptos.sh: $_dir: a file did not compile" >&2; exit 1; }
    done
}

# where PORT: the folder that a port this one needs is installed in: its app,
# or /usr/local (devkit install --system).
where() {
    if [ -d "/apps/$1" ]; then echo "/apps/$1"; else echo /usr/local; fi
}

# archive LIB DIR: build/LIB of all objects in build/DIR.
archive() {
    rm -f "build/$1"
    sed "s|.*/|build/$2/|; s|\.c\$|.o|" "build/$2/list" > "build/$2/objects"
    ar rcs "build/$1" "@build/$2/objects"
}

# LeptOS's compiler before 28 December 2026 has no byte swaps: a program with
# htons() does not link. Say so now, not after minutes of compiling.
check_leptos_cc() {
    mkdir -p build
    printf '#include <arpa/inet.h>\nint main(int c, char **v) { (void)v; return !htons(c); }\n' > build/check.c
    leptos-cc -o build/check build/check.c 2> /dev/null || {
        echo "build-leptos.sh: this LeptOS is too old for the port (its compiler lacks htons): update it" >&2
        exit 1
    }
}
