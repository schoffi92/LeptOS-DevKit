# XZ Utils for LeptOS

xz 5.8.5, built with the devkit as a pack, `xz.lapp`: packs and unpacks `.xz` and
`.lzma` files. Once the pack is installed, type `xz`.

```sh
./build.sh          # fetch, patch, build: xz.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install xz.lapp
```

On LeptOS itself, `devkit install xz` builds and installs it
(`build-leptos.sh`).

## Use

```sh
xz big.log                      # big.log.xz in its place
xz -d big.log.xz                # and back
xz -dc source.tar.xz | tar xf - # a .tar.xz
xz -l big.log.xz                # its sizes
```

There is no `unxz` or `xzcat`: they are `xz -d` and `xz -dc`.

## How it differs

| | On LeptOS |
|---|---|
| `-9` | needs 674 MB of memory to pack, `-6` (the default) 94 MB. Without it xz says "Not enough space", which means memory |
| **File times** | RatFS keeps none, so the new file does not get the old one's |
| `xzgrep`, `xzdiff`, ... | left out |

## Tests

On LeptOS itself, the xz built there reads XZ Utils' own test files as it should, and what it
packs comes out the same. `test/run_leptos_tests.sh` runs the pack's own program with
LeptOS's own C library in the simulator: 22 checks, among them XZ Utils' own
good, bad and unsupported files, and files exchanged with the PC's xz both ways.
