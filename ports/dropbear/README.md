# Dropbear SSH for LeptOS

Dropbear 2026.95, built with the devkit as a daemon pack:
`dropbear.lapp`. It holds:

- the server, `bin/dropbear`, which svcd runs as the service `dropbear`;
- the client tools: `dbclient` (an `ssh` client), `scp`, `dropbearkey`
  and `dropbearconvert`.

Once the pack is installed they are in `/apps/dropbear/bin`. `dropbear`
starts by its name alone; the others need the whole path (packs are not on
`PATH`: only a program named
like its pack starts by its name alone).

```sh
./build.sh          # fetch, patch, build: dropbear.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install dropbear.lapp
```

On LeptOS itself, `devkit install dropbear` builds and installs it
(`build-leptos.sh`).

## The server

Installing writes `/etc/services.d/dropbear.conf` with the service off:
an SSH server listens on the network, so starting it is your choice.

```sh
sudo service start dropbear          # now
sudo service enable dropbear         # ... and at every boot (or Settings > Services)
service log dropbear                 # what it says (sudo)
```

LeptOS's firewall refuses connections from outside unless a rule lets them
in, so allow the port too:

```sh
sudo fw add allow in tcp port 22
```

It runs `dropbear -F -R` as root on port 22: in the foreground, as svcd
wants, and making its host keys on the first connection, in
`/etc/dropbear`. Change the arguments with `args =` in the service's file
(`-p 2222` for another port, for example).

**Logins are by key only.** Put your public key in
`~/.ssh/authorized_keys` on LeptOS. Neither that file nor `~/.ssh` may be
writable by anyone else, as with OpenSSH. Then, from your computer:

```sh
ssh jack@leptos-device
scp -O file.txt jack@leptos-device:      # -O: the scp protocol (see below)
```

A login gets your shell (`/bin/sh`) with a pseudo-terminal, or runs a
command without one. Port forwarding works both ways: `-L` (the server
connects for you) and `-R`.

## The client

```sh
/apps/dropbear/bin/dropbearkey -t ed25519 -f ~/.ssh/id_dropbear   # a key, once
/apps/dropbear/bin/dbclient -i ~/.ssh/id_dropbear user@host
/apps/dropbear/bin/scp -i ~/.ssh/id_dropbear file user@host:
```

`dbclient` asks to accept a new host key and keeps it in
`~/.ssh/known_hosts`. It takes passwords too (for servers elsewhere).
`dropbearconvert` turns OpenSSH private keys into Dropbear's format and
back.

## How it differs

| Dropbear wants | On LeptOS |
|---|---|
| to fork a child for each connection and hand it the socket | a forked child gets no sockets on LeptOS, and there is no `fexecve`. The patch keeps the socket in the server and relays it: the child gets two pipes, which `fork` does pass on, and runs the session on them (`src/leptos-relay.c`). The server moves the bytes, up to 32 connections at once |
| `crypt` and `getspnam` for passwords | neither, and `/etc/shadow` holds LeptOS's own hashes: the server takes keys only (`localoptions.h`) |
| unix-domain sockets for agent forwarding and streamlocal forwarding | none on LeptOS: off, on both sides |
| an `sftp-server` | none: OpenSSH's `scp` uses SFTP since 9.0, so give it `-O` for the old scp protocol, which works |
| a pty's name (`ttyname`), to own it, and to open it again as the controlling terminal | LeptOS's ptys have no names: the patch makes the session's pty its controlling terminal with `setsid` and `TIOCSCTTY`, and owns nothing |
| `syslog` | none: messages go to stderr, which svcd keeps (`service log dropbear`). `compat/syslog.h` gives the names, which do nothing |
| `initgroups` | `leptos.c`: nothing to do, as LeptOS has no supplementary groups |
| `gethostname` | `leptos.c`: `uname`'s node name |
| `getrlimit` (no core files) | none, and no core files: the patch skips it |
| `/etc/dropbear` for the host keys | the patch makes it (mode 700) |
| `read` and `write` returning `ssize_t` | they return `int` on LeptOS (newlib's default). `atomicio` calls them through a pointer that says `ssize_t`, so the patch takes the low 32 bits, or a `-1` would read as 4294967295 |
| a main stack of some megabytes | 16 KiB unless a program asks: `leptos.c` asks for 1 MiB (`posix_stack_size`) |
| `sys/un.h`, `netinet/ip.h` | `compat/`: the few names Dropbear uses |

Each change in `leptos.patch` is under `DROPBEAR_LEPTOS`, which
`localoptions.h` sets.

## Tests

`test/run_host_tests.sh` builds Dropbear on Linux or WSL with the same
patch and options (`DROPBEAR_LEPTOS` on), runs the server as you on
127.0.0.1 with its files in `~/.cache/leptos-dropbear-tests`, and checks:

- commands, exit status, stdin and stdout, and 8 MiB each way;
- that a session's process holds no socket, only pipes, as a forked child
  on LeptOS will;
- `SSH_CLIENT` and the log, which need the relayed connection's addresses;
- 5 sessions side by side, then a client killed in the middle: its session
  ends, and the server stays and serves the next;
- a pty that is the shell's controlling terminal, with the client's
  window size;
- `scp` both ways, forwarded ports (`-L` and `-R`), an unknown key refused, and
  the host key made in a folder that wasn't there.

All of them pass.

On LeptOS itself (in QEMU, the pack that LeptOS built), with OpenSSH on a
PC as the other side, these worked: commands and their exit status, 4 MiB
each way, 4 sessions at once, a terminal with the client's size, `scp`
both ways, `-L`, rsync over it, an unknown key refused, and `dbclient` to
OpenSSH. `-R` was not tried there.

The server needs a LeptOS from 28 December 2026 or later. On an older one
a terminal session ends as soon as it starts, and long output may lose or
gain bytes: both were faults in LeptOS's C library.
