# nano for LeptOS

GNU nano 9.4, a small text editor for the terminal, built with the devkit
on `ports/ncurses` as a pack: `nano.lapp`. It holds `bin/nano`, a global
`etc/nanorc` and nano's syntax colouring files (`share/nano/*.nanorc`).
Once the pack is installed, run it from a shell as
`/apps/nano/bin/nano file` (packs are not on `PATH`), or from the
desktop, which opens it in a Terminal.

```sh
./build.sh          # fetch, patch, build: nano.lapp (on Linux or WSL)
./build.sh clean
pkg install nano.lapp
```

On LeptOS itself, `devkit install nano` builds and installs it
(`build-leptos.sh`), and `ncurses` before it.

## What works

Editing, search and replace (with regular expressions), cut and paste,
undo, several buffers, syntax colouring (C, Lua, Python, shell, Markdown,
JSON and 30-odd more), the file browser (`^T` at a file prompt), lock
files, backups, and `^T ^Z` to suspend it in a shell. Your own settings go in
`~/.config/nano/nanorc`.

Running a command (`^T`) goes through `/bin/sh`. The spell checker runs
`hunspell` or `spell`, and the formatter and linter run what a syntax file
names: LeptOS has none of those, so nano says it can't run them.

## How it differs

| nano wants | On LeptOS |
|---|---|
| a terminfo entry for `$TERM` | built into ncurses (`ports/ncurses`): `ansi`, which the Terminal sets, and the usual ones for ssh logins (`xterm`, `xterm-256color`...). The Terminal lacks scrolling regions and insert or delete of lines, so ncurses redraws instead |
| the Linux console (`TIOCLINUX`, `VT_GETSTATE`): Shift and Ctrl with the arrow keys | the patch: off. gcc says `__linux__`, so `src/definitions.h` takes it back. The Terminal sends the modifiers itself (`\E[1;5D`), as xterm does |
| `basename`, `dirname` | `leptos.c`: `<libgen.h>` declares them, but the libc has neither |
| `getpwent` (`~user` completion) | `leptos.c`: reads `/etc/passwd` |
| `gethostname` (lock files) | `leptos.c`: `uname`'s node name |
| `ttyname_r` (gnulib's `getlogin_r`) | `leptos.c`: `ttyname`, copied |
| `getrlimit` (gnulib's `getdtablesize`) | the patch: `sysconf(_SC_OPEN_MAX)` |
| `program_invocation_short_name` (gnulib's `getprogname`) | the patch: the libc has it but declares it only for Cygwin, so `getprogname.c` declares it |
| a main stack of some megabytes | 16 KiB unless a program asks: `leptos.c` asks for 1 MiB (`posix_stack_size`) |
| bracketed paste (`\E[?2004h`) | the Terminal doesn't have it, and ignores it: a paste comes as if typed, so auto-indent may indent pasted lines again (`M-I` turns it off) |

The Terminal's font has Latin letters with accents but no box drawing
characters, and LeptOS starts programs with `LANG=C`, so nano works in
ASCII unless `LANG` names a UTF-8 locale (`LANG=C.UTF-8`).

## Tests

`test/run_host_tests.sh` builds ncurses and nano on Linux or WSL with the
same patches, built-in terminal descriptions and `leptos.c`, then:

- runs nano in a pseudo-terminal with `TERM=ansi`, drawn on
  `test/leptos_term.py`, a screen that does only what the Terminal was
  seen to do in the simulator. It types and saves a file, uses the
  Terminal's keys, scrolls through 200 lines, searches, colours C and
  scrolls a long line sideways. Every escape sequence nano sends must be
  one the Terminal knows. The same nano with `TERM=xterm` fails that check
  (scrolling regions, alternate screen), so the check catches what it
  should;
- tests `leptos.c` (`test/stand_ins.c`): `basename` and `dirname` against
  POSIX's examples, `getpwent`, `gethostname`, `ttyname_r`.

All of them pass. The first group also passed with nano running on LeptOS
(in QEMU, built there), on a pseudo-terminal of Dropbear's and the same
screen on the PC. In the Terminal itself nobody has tried it yet.
