# software: the LeptOS Software Center

Finds, installs and updates apps, and LeptOS itself, from sources you choose:
a window on MGF, and the command `scpt`. How to use it and how to publish a
source: [docs/software-center.md](../../docs/software-center.md).

## Building

On the PC, `make lapp`; on LeptOS, `devkit install software`, or here:

    make DEVKIT= lapp
    sudo pkg install software.lapp

`make test` builds it for this Linux machine and runs `test/*.sh` (needs a C
compiler, libcurl, cJSON, zlib, minisign, Python 3 and git). They use a folder
in `/tmp` in place of the system, and stand-ins for `pkg` and `lpatch`.

## The parts

| File | What |
|---|---|
| `scpt.c`, `gitsrc.c` | the command; git sources |
| `window.c` | the window; it runs `scpt --plain` for everything it does |
| `root.c` | `software-root`: the only part that runs as root; checks all again, then installs |
| `check.c` | `software-check`: looks for updates every day or every Monday, if the user wants that; only notifies |
| `store.c`, `common.c` | sources, lists, keys, installed records; shared by the others |
| `mkrepo.c` | makes and signs a source's list |
| `mo.c` | compiles the translations where there is no `msgfmt` |
