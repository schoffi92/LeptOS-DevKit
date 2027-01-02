# fd for LeptOS

fd 10.5.2, built with `ports/rust` as a pack, `fd.lapp`: finds files and folders
by name, and can run a command for each. Once the pack is installed, run it
from a shell as `fd`.

```sh
./build.sh          # fetch, patch, build: fd.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install fd.lapp
```

## Use

```sh
alias fd=/apps/fd/bin/fd                # if your shell has aliases
fd report                               # a name with "report" in it, here and below
fd -e png . ~/Pictures                  # all .png files there
fd -t d -d 2                            # folders, two levels deep
fd -S +1m                               # files larger than 1 MB
fd -e txt -x wc -l                      # a command for each file
fd -e txt -X grep -l needle             # one command for many files
```

It leaves out hidden files (`-H` shows them) and what `.gitignore`, `.ignore`
and `~/.config/fd/ignore` name (`-I`). `fd --help` tells all of it.

## How it differs

| | On LeptOS |
|---|---|
| **Files by time** (`--changed-within`, `--changed-before`) | RatFS, the system disk, keeps no file times: they count as 1970. `--changed-within` finds nothing there and `--changed-before` everything. **Don't delete by it.** On ext2 it works |
| **Threads** | one, as there is one CPU. `-j` can ask for up to 8, or 2 with `-x`: a program has 32 descriptors, and without a free one fd would leave out folders and not say so |
| `-X` | a program starts with 64 arguments and 4096 bytes, environment included, at most. fd runs the command as often as it takes, with up to 60 at once |
| `-l` | LeptOS's `ls` without `--color` |
| `-0 -x` | the NUL comes right after each command's output. With one thread, upstream's fd writes them all at the end |
| `--gen-completions` | left out |

## Tests

On LeptOS 2027.1 itself the pack was installed, and it found a file. The program of the pack itself is
tested, not a build for the PC:

- `test/run_host_tests.sh` runs it on Linux or WSL, on a C library that behaves
  as LeptOS's (`ports/rust/test/shim`): fd's own tests (123), with one CPU and
  with 12, and checks of what is in the table above.
- `test/run_leptos_tests.sh` runs it with LeptOS's own C library in the
  simulator: 17 checks. Not tried there: `-l`, and commands other than fd
  itself, as the simulator's are built for the PC.
