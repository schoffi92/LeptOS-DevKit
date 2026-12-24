# The LeptOS simulator

The simulator runs a Lua app on your own PC, on a LeptOS screen in a
window, before you take it to LeptOS. It is not an emulator: LeptOS's own
programs (the display server, the file system's rules, the Terminal,
the dialogs, `/bin/lua` and its modules, `sh` and its tools) are built
for the PC and run on a small stand-in for the LeptOS kernel. Your app
sees the same `/`, the same users, the same Lua modules, the same
`io.popen("ls")` as on LeptOS.

It runs on Linux and on Windows 10 (1803 or later) and 11. It runs Lua
apps (`lua-window`, `lua-terminal`). A C program is built for LeptOS, not
for the PC, so it does not run here.

## Running an app

In a project made from a Lua template:

    make run

This makes the pack, as `make lapp` does, and starts it in the simulator.
The simulator's screen opens as a window. Closing the window, or the app
ending, ends the simulator.

`make run` calls `bin/leptos-sim`. You can call it yourself:

    leptos-sim counter.lapp
    leptos-sim --lang hu counter.lapp
    leptos-sim --screen 1280x800 --scale 2 counter.lapp

On Windows without WSL, in cmd or PowerShell, use `bin\leptos-sim.cmd`
with the same options. On WSL, `LEPTOS_SIM_HOST=windows leptos-sim ...`
(or `make run` with it set) runs the Windows simulator, as a window on
the Windows desktop. Without it, WSL runs the Linux one, which needs
WSLg.

| Option | |
|---|---|
| `--as UID` | the user the app runs as: 1000 (`jack`, the default) or 0 (`root`) |
| `--lang CODE` | the language, e.g. `hu`, `de`, `fr` (default: jack's choice in the simulated machine's settings, else English) |
| `--screen WxH` | the screen's size (default 1024x768) |
| `--scale N` | the window's size on the PC: each LeptOS pixel as N×N (1 to 4) |
| `--mount F` | also mount another pack or app folder at `/apps/<name>` (an app yours opens) |
| `--test SCRIPT` | drive the app from a script (see below) |
| `--fresh` | start again from a new disk (see below) |
| `--driver PROGRAM` | run the simulator's PROGRAM beside the app (`simdriver` is what `--test` uses) |

An app's folder instead of a pack also runs (`leptos-sim myfolder`). The
folder has to be laid out as the pack is: `manifest.json`, with every file
at the path its `"files"` list gives (`share/<name>/main.lua`, ...). Then
an edited script is used on the next run, with no `make lapp` between.
The lua-window template keeps its scripts at the top, so `make run` uses
the pack.

## Running a program

After `--`, a program and its arguments run on the simulated LeptOS
instead of an app, with no window needed; its exit status is
`leptos-sim`'s. With `--mount`, a pack is there for it at `/apps/<name>`:

    leptos-sim --as 1000 --mount notes.lapp -- lua --test /apps/notes

That is what the lua-app template's `make test` does: its unit tests
(`tests/*.lua`, `lua_api.md`, "test"), with a line for each case and an
exit status of 0 only if all passed. A program runs as root unless
`--as` says otherwise.

## The simulated machine's disk

The simulator's `/` is a folder on your PC, made from this devkit's
`sim/<host>/root` on the first run and kept between runs. What your app
writes to jack's home (`~/.config/<app>`, documents it saves) is there
on the next run, as on a real machine:

- Linux: `~/.local/share/leptos-sim/root`
  (`$XDG_DATA_HOME/leptos-sim/root`)
- Windows: `%LOCALAPPDATA%\leptos-sim\root`

`LEPTOS_SIM_STATE` names another folder (on Windows, one on a Windows
drive). `--fresh` starts again from the devkit's root, and so does the
first run with a new devkit. The files are the PC's own: you can look at
what your app wrote, or put a file there for it to open.

Owners and modes are kept as LeptOS keeps them. jack cannot write in
`/usr` and `/tmp` is shared, as on LeptOS. On Windows the modes are kept
in a hidden part (an NTFS stream) of each file.

## Scripted tests

`--test SCRIPT` runs the app and, beside it, a script that types into it
and checks what it wrote. The script is a text file on your PC. For an
app that asks for a name and saves it:

    # a clean start, then type a name and check the saved file
    rm /home/jack/.config/greeter/name
    wait
    type Ada
    key enter
    sleep 500
    shot greeted
    file /home/jack/.config/greeter/name Ada

| Line | |
|---|---|
| `wait` | until a window is active that was not before the last key (the app's, a dialog it opened), and has held still for 300 ms; 10 s at most |
| `type TEXT` | type it (US keys: letters, digits, space, `. , - / _ :`) |
| `key NAME` | `enter`, `esc`, `tab`, `backspace`, `up`, `down` |
| `sleep MS` | wait that long |
| `shot NAME` | the screen as `NAME.png`, in `$LEPTOS_SIM_SHOTS` (default: the current folder) |
| `file PATH TEXT` | PASS if the LeptOS file PATH holds TEXT (and a newline at most) |
| `rm PATH` | delete the LeptOS file PATH, if it is there (a clean start) |

Blank lines and lines starting with `#` are skipped. Every check prints
`PASS` or `FAIL`. The app is stopped when the script ends, and
`leptos-sim` exits with the number of failures. A test needs no screen:
with `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy` set, it runs without
a window or sound (on a build server too).

## What is not as on LeptOS

- No network: `audio.radio` reaches no station.
- A C program does not run (see above). A Lua app that starts one of the
  system's programs gets the simulator's set: `sh`, `ls`, `cat`, `grep`,
  `sed`, `find`, `sort`, `tar`, `zip`, `unzip`, `gzip` and the rest of
  the shell's tools, `lua`, the Terminal and the dialogs. Programs such
  as the desktop, the file manager or `pkg` are not there.
- Only your app runs, and no desktop: no taskbar, no other apps' windows.
- The speed is the PC's, not LeptOS's.
- Windows: names are not case-sensitive (`Notes` and `notes` are one
  file), and an environment variable set to `""` is removed.

Test on LeptOS before you publish an app: the simulator is for the many
small runs while you write it.
