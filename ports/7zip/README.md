# 7-Zip for LeptOS

7-Zip 26.06, built with `ports/clang` as a pack, `7zz.lapp`: packs and unpacks
7z, zip, tar, gz, bz2 and xz, and unpacks rar, iso, cab and many more. Once the
pack is installed, type `7zz`.

```sh
./build.sh          # fetch, patch, build: 7zz.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install 7zz.lapp
```

## Use

```sh
7zz a photos.7z Pictures/           # pack a folder
7zz a -tzip photos.zip Pictures/    # as zip
7zz a -p -mhe=on secret.7z notes/   # with a password, names hidden too
7zz l photos.7z                     # what is in it
7zz x photos.7z -oelsewhere         # unpack, with folders
7zz t photos.7z                     # is it whole?
```

## How it differs

| | On LeptOS |
|---|---|
| **File times** | RatFS keeps none: archives made there say 1970, and `7zz u`, which replaces older files, can't tell which are older |
| **Links** | are followed unless `-snl` is given, as in upstream |
| **Threads** | as many as there are CPUs, which is one |

It is under the LGPL, except for the RAR code, which may not be used to make a
RAR packer: `LICENSE`, and `unRarLicense.txt` in the pack.

## Tests

On LeptOS 2027.1 itself the pack was installed, and it packed and tested a file. `test/run_leptos_tests.sh` runs the pack's own program with
LeptOS's own C library in the simulator: 20 checks. They pack and unpack each
format, compare with Python's own modules, and cover passwords, volumes and a
folder of 3000 files. Unpacking rar has not been tried.
