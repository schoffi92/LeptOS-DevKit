# micro for LeptOS

micro 2.0.15, a terminal text editor with the keys people know from
desktop editors (Ctrl-S, Ctrl-Q, Ctrl-C, Ctrl-V, Ctrl-Z, Ctrl-F), built
with `ports/go` (`GOOS=leptos`) as a pack: `micro.lapp`. It holds
`bin/micro`, one Go program with micro's syntax files, colour schemes,
help and Lua plugins inside. Once the pack is installed, run it from a
shell as `/apps/micro/bin/micro file` (packs are not on `PATH`), or from
the desktop, which opens it in a Terminal.

```sh
./build.sh          # Go (ports/go), micro and its modules, patch, build: micro.lapp
./build.sh clean
pkg install micro.lapp
```

## What works

Editing, undo, search and replace (regular expressions), selection
with Shift and the arrows, copy and paste (micro's own clipboard: LeptOS
has no `xclip`), several files in tabs and splits (`Ctrl-E vsplit file`),
syntax colouring for 150-odd languages, the command bar (`Ctrl-E`),
help (`Ctrl-G`), Lua plugins (`linter`, `autoclose`, `comment`...),
backups and resizing. The terminal pane (`Ctrl-E term`) runs a command or
a shell in a pseudo-terminal of its own. Settings go in
`~/.config/micro/settings.json`.

## How it differs

| micro wants | On LeptOS |
|---|---|
| `golang.org/x/sys/unix` | `files/vendor/golang.org/x/sys/unix`: what micro's packages use of it (termios, window size, `openpty`), on LeptOS's libc as `ports/go` calls it. LeptOS has no `TCGETS`/`TCSETS` ioctls: `IoctlGetTermios` and `IoctlSetTermios` call `tcgetattr` and `tcsetattr`. `mkdefs.sh` makes its types from the devkit's headers |
| `creack/pty`: `/dev/ptmx`, `ptsname` | `openpty` from the libc (`files/vendor/github.com/creack/pty`); the ends have no names |
| `/dev/tty` (tcell) | tried first, else standard input and output, which a program from the Terminal has on its pseudo-terminal |
| tcell's `ansi`, an MS-DOS ANSI.SYS-like terminal | the patch: the description of LeptOS's Terminal that `ports/ncurses` has (`leptos\|ansi`): 16 colours, `\E[0m`, cursor hiding, xterm's keys (Delete, End, Page Up and Down, F1-F12), no line drawing. The stock one used `\E[11m` and PC code points for lines, and `\E[0;10m` |
| keys with modifiers (`\E[1;2C`, Shift+Right) from `\EOC`-style keys only | the patch: tcell takes them from `\E[C`-style keys too, as the Terminal sends its arrows, Home and End |
| a build tag for its platform | the patch: `leptos` next to the other Unixes in micro (`internal/action`), tcell, `x/term`, `go-isatty`, `creack/pty` and `micro-editor/terminal` |

The Terminal has no mouse reporting, no alternate screen and no
bracketed paste: micro works with the keyboard, leaves its last screen
behind when it quits, and a paste comes as if typed. LeptOS starts
programs with `LANG=C`, so micro draws in ASCII (`|` between splits) and
shows other characters as `?` unless `LANG` names a UTF-8 locale
(`LANG=C.UTF-8`); the Terminal's font has Latin letters with accents but
no box drawing.

## Tests

The simulator runs only Lua apps, so micro hasn't run on LeptOS yet.
`test/run_host_tests.sh` builds micro from the same sources for Linux or
WSL with `ports/go`'s host test build (`GOOS=leptos` with the tag
`leptoshost`, on glibc), and `test/micro_pty.py` drives it in a
pseudo-terminal of 80x25 with `TERM=ansi` and `LANG=C`, drawn on
`ports/nano/test/leptos_term.py`, a screen that does only what the
Terminal does: typing, Delete, End, saving, quitting with the terminal
restored, the file type and syntax colours, help, splits, selection with
Shift+Right, copy and paste, resizing (`SIGWINCH`) and the terminal pane.
Every escape micro sends must be one the Terminal knows.

The LeptOS binary imports 97 functions, all of them in the devkit's
`lib/libc.so`.
