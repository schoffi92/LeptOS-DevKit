# ncurses for LeptOS

ncurses 6.6, the wide-character libraries (`ncursesw`, `panelw`, `menuw`,
`formw`), static, with their headers. They are for full-screen terminal
programs: `ports/nano` is built on them.

```sh
./build.sh            # fetch, patch, build: dist/ (on Linux or WSL)
./build.sh install    # and include/ncursesw/, lib/lib*w.a, lib/pkgconfig/*w.pc
./build.sh clean
```

**On LeptOS itself** `devkit install ncurses` builds the same libraries
with `build-leptos.sh` and installs them as a pack, `ncurses.lapp`:
headers in `/apps/ncurses/include/ncursesw`, libraries in
`/apps/ncurses/lib`, and the program `tput`.

```sh
export PKG_CONFIG_PATH=/apps/ncurses/lib/pkgconfig
leptos-cc $(pkg-config --cflags ncursesw) -o app app.c $(pkg-config --libs ncursesw)
/apps/ncurses/bin/tput colors
```

`generated/` holds what `configure` and ncurses's own tools make, which
do not run there (`ports/mk-leptos.sh`).

A program of yours:

```sh
leptos-cc -DNCURSES_STATIC -Iports/ncurses/dist/include/ncursesw -o app app.c \
    ports/ncurses/dist/lib/libncursesw.a
```

or `PKG_CONFIG_LIBDIR=ports/ncurses/dist/lib/pkgconfig pkg-config --cflags --libs ncursesw`.

## The terminal descriptions are built in

LeptOS has no terminfo database, and a pack would rather not carry one,
so ncurses is built with `--disable-database` and these descriptions
compiled into the library (`--with-fallbacks`):

- **`ansi` and `leptos`**: LeptOS's Terminal, which sets `TERM=ansi`;
- for logins over ssh from elsewhere: `xterm`, `xterm-256color`, `vt100`,
  `vt220`, `linux`, `screen`, `screen-256color`, `tmux-256color`, `dumb`.

Another `TERM` is not found: a program says so (`Error opening terminal`)
and stops. Neither `TERMINFO` nor `~/.terminfo` is looked at.

## The Terminal's description

`leptos.patch` adds `leptos|ansi|LeptOS Terminal` to `misc/terminfo.src`,
and renames the stock `ansi` (an MS-DOS ANSI.SYS-like terminal, which
nothing else in that file uses) to `ansi-pc`. The stock `ansi` would be
wrong here: it uses insert and delete of characters and lines and a line
drawing character set, which the Terminal ignores.

The entry was written from tests in the simulator, sequence by sequence.

| The Terminal does | It doesn't |
|---|---|
| cursor addressing (`cup`, `hpa`, `vpa`, `cuf`, `cub`), save and restore (`sc`, `rc`) | insert or delete of characters (`ich`, `dch`, `ech`, insert mode) |
| erasing (`clear`, `ed`, `el`, `el1`) | insert or delete of lines (`il`, `dl`) |
| bold, reverse, 16 colours (`setaf`, `setab`, `op`) | scrolling regions (`csr`), index and reverse index (`ind` other than at the bottom, `ri`) |
| hiding the cursor (`civis`, `cnorm`) | an alternate screen (`smcup`) |
| wrap at the last column, on the next character (`am`, `xenl`); a line feed on the last row scrolls the screen | line drawing characters (`smacs`), 256 colours, dim, underline, italic |

So ncurses redraws what moves instead of scrolling a region, which is
more output but looks the same. A full-screen program leaves its last
screen behind when it exits, since there is no alternate screen.

Keys are xterm's: the arrows, Home (`\E[H`), End (`\E[F`), Insert, Delete,
Page Up and Down (`\E[2~`, `\E[3~`, `\E[5~`, `\E[6~`), and Backspace sends
DEL. `smkx` is `\E[?2027h`, which asks the Terminal for the F-keys (F1-F4
as `\EOP`..`\EOS`, F5 on as `\E[15~`..) and for keys with modifiers
(`\E[1;5D`, Ctrl+Left), the way xterm sends them.

## Tests

`ports/nano/test/run_host_tests.sh` builds this ncurses for Linux or WSL
with the same patch and fallbacks, and runs nano on a screen that does
only what the Terminal does: every sequence nano sends must be one of
the left column above. On LeptOS itself (in QEMU), nano passed the same
test, and `tput` and a program built with `ncursesw.pc` ran.
