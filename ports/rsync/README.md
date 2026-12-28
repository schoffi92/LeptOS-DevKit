# rsync for LeptOS

rsync 3.5.2, built with the devkit as a pack, `rsync.lapp`: copies files and
folders, here or to and from another computer, and sends only what changed.
Once the pack is installed it is `/apps/rsync/bin/rsync` (packs are not on
`PATH`).

```sh
./build.sh          # fetch, patch, build: rsync.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install rsync.lapp
```

On LeptOS itself, `devkit install rsync` builds and installs it
(`build-leptos.sh`).

## Use

```sh
alias rsync=/apps/rsync/bin/rsync                       # if your shell has aliases
rsync -av ~/Documents/ /mnt/usb/Documents/              # here
rsync -av ~/Documents/ jack@server:Documents/           # over SSH
rsync -av jack@server:music/ ~/Music/
rsync -av rsync://mirror.example.org/pub/ ~/pub/        # from an rsync server
```

**SSH** is Dropbear's `dbclient`, from the `dropbear` pack, unless `-e` or
`RSYNC_RSH` names another. For a key of yours:

```sh
export RSYNC_RSH="/apps/dropbear/bin/dbclient -i $HOME/.ssh/id_dropbear"
```

**From another computer to LeptOS:** with Dropbear's service running there,
say where rsync is:

```sh
rsync -av --rsync-path=/apps/rsync/bin/rsync src/ jack@leptos-device:src/
```

## RatFS, the system disk

RatFS has no hard links, and can cut a file only to nothing. ext2 does
both. So with files on RatFS:

| | |
|---|---|
| `-H` | makes copies where it would link |
| `--inplace` | fails (exit status 23) for a file that got shorter, and leaves the old end on it. Run it again without `--inplace` |

A file changed and copied again within the same second may be missed, as
times are whole seconds on LeptOS.

**Files without a time.** RatFS keeps file times since 28 December 2026.
A file from before that has none until it is next written or `touch`ed, and
an older LeptOS keeps none at all. rsync can't tell whether such a file
changed, so it compares the contents, which is correct but slower (between
two disks of one machine it copies it again; `-c` compares first). The file
arrives with the date of the copy, and `-u` can't protect it: it counts as
the newest when sent and as the oldest when written over.

## How it differs

| rsync wants | On LeptOS |
|---|---|
| `openat` and its kin, `O_NOFOLLOW`, a descriptor for a directory | none; the headers have the names, and `open` ignores the flags. The patch takes the names away, so that rsync uses its code for systems without them, and mends where that was incomplete |
| a daemon (`rsync --daemon`) | refused. It would need those calls or `chroot` to keep clients inside its folders, and a forked child gets no sockets. SSH does the job |
| to fork while it receives from an `rsync://` server | the child would have no connection. The process that has it stays behind and passes the bytes through pipes (`leptos.c`) |
| a file's number, for `-H` | the libc's `st_ino` has 16 bits, so two files could look like one. The patch asks the file system for all 32 |
| times | sends "now" for files without any, or the other side would skip a changed file of the same size |
| `socketpair` | pipes |
| extended attributes, ACLs, device files | none: `-X` and `-A` are left out, `-D` can only make FIFOs |
| xxHash, zstd, LZ4, OpenSSL | not in the devkit: MD5 and zlib, which every rsync has |
| a main stack of some megabytes | 1 MiB, asked for in `leptos.c` |

**Symbolic links.** On other systems rsync 3.4 and later hold on to each
folder while they write, so that nobody can swap one for a link in between.
Here it can only look first. Don't run it as root into a folder that people
you don't trust can write to.

## Tests

On LeptOS itself (in QEMU, files on RatFS), the pack that LeptOS built
passed these: local copies with their times, nothing sent the second time,
one changed file, `-u`, `--delete`, `--inplace` with a longer file, an
`rsync://` server both ways and with `-z`, over SSH both ways with
`dbclient`, and from a PC to LeptOS and back through Dropbear. They were
run by hand; there is no script for them here. The scripts:

- `test/run_host_tests.sh` builds the same patched source on Linux or WSL and
  makes the system behave as LeptOS and RatFS do (`leptosish.c`: no sockets
  after `fork`, no times, no links, and any call LeptOS lacks ends the
  program). 54 checks: local copies, `rsync://` both ways, SSH both ways and
  from either end, with this machine's own rsync as the partner.
- `test/run_leptos_tests.sh` runs the pack's own program with LeptOS's C
  library in the simulator, sending to an rsync server on the PC: 7 checks.
  The simulator has no `fork`, so it can't try receiving, local copies or
  SSH.
