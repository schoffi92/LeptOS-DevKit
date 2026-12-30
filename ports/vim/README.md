# Vim for LeptOS

Vim 9.2.1611 with all its features ("huge"), built with the devkit and
`ports/ncurses` as a pack, `vim.lapp`: the editor, with syntax colours, help
and spell checking, and `xxd`. Once the pack is installed, type `vim`; the
other one is `/apps/vim/bin/xxd`.

```sh
./build.sh          # fetch, patch, build: vim.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install vim.lapp
```

On LeptOS itself, `devkit install vim` builds and installs it
(`build-leptos.sh`), and `ncurses` before it.

## Use

```sh
vim notes.txt
vim -d old.c new.c          # two files side by side
/apps/vim/bin/xxd file.bin  # its bytes
```

`:help` has the manual and `:Tutor` a first lesson. Your settings go into
`~/.vimrc`.

## How it differs

| | On LeptOS |
|---|---|
| **First start** | unpacks Vim's 2500 or so runtime files into `~/.cache/vim-<id>`: a pack holds at most 256. A new version of the pack gets a new folder; you can delete the old one |
| **Encoding** | always UTF-8, whatever `$LANG` says |
| **Left out** | translated messages and tutors, spelling for other encodings than UTF-8, `version5` to `version9` and `todo` in the help, the mouse on a text console, windows (gvim), `:python` and the other languages. Vim's own script is there |
| `:terminal`, `:!` | are built in, but not tried: the simulator can't start programs from Vim |
| **Channels** | over TCP; LeptOS has no Unix domain sockets |

## Tests

On LeptOS itself, it has been built and started, and unpacks its files. `test/run_leptos_tests.sh` runs the pack's own programs with
LeptOS's own C library in the simulator: 11 checks, of a script (files, syntax,
help, spelling, undo), of editing and what the screen shows, of encryption and
of `xxd`.
