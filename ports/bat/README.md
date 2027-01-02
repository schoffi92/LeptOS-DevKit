# bat for LeptOS

bat 0.27.0, built with `ports/rust` as a pack, `bat.lapp`: shows files as `cat`
does, with syntax colours, line numbers and a pager. Once the pack is installed,
type `bat`.

```sh
./build.sh          # fetch, patch, build: bat.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install bat.lapp
```

## Use

```sh
bat main.c
bat -r 40:60 main.c         # some lines
bat -A config               # tabs, spaces and line ends
curl -s example.com | bat -l html
bat --list-themes
```

In a pipe it is plain `cat`. Settings go into `~/.config/bat/config`.

## How it differs

| | On LeptOS |
|---|---|
| **Pager** | LeptOS has no `less`, so bat uses the pager built into it: arrows, Page Up and Down, `q`. With `less` there, or `--pager` or `$BAT_PAGER`, it uses that |
| **Git** | no marks for changed lines (`--diff`): left out |

## Tests

On LeptOS 2027.1 itself the pack was installed, and it showed a file. The program of the pack itself is
tested, not a build for the PC:

- `test/run_host_tests.sh` runs it on Linux or WSL, on a C library that behaves
  as LeptOS's (`ports/rust/test/shim`): bat's own tests (298), with one CPU
  and with 12. One is left out, as LeptOS words its error for a folder
  differently.
- `test/run_leptos_tests.sh` runs it with LeptOS's own C library in the
  simulator: 12 checks. The built-in pager's keys are not among them.
