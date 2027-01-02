# VNC for LeptOS

A VNC server for LeptOS's screen and a VNC viewer, as two packs:

- `vncd.lapp`: the server, which svcd runs as the daemon `vncd`, and
  `vncpasswd`, which sets its password. Any VNC viewer elsewhere then
  shows this screen, with its keyboard, mouse and clipboard;
- `vncview.lapp`: the viewer, an app with a window, for any VNC server.

Both are LeptOS programs written for this port, on LibVNCServer's two
libraries (GPL-2.0), which do the protocol.

```sh
./build.sh          # fetch, patch, build: both packs (on Linux or WSL)
./build.sh clean
sudo pkg install vncd.lapp
sudo pkg install vncview.lapp
```

On LeptOS itself, `devkit install vnc` builds and installs the server, and
`devkit install vncview` the viewer (`build-leptos.sh`, and
`../vncview/build-leptos.sh`).

## The server

Installing leaves the service off. It does not start without a password:

```sh
sudo /apps/vncd/bin/vncpasswd        # asks for it; a second one is for watching only
sudo daemon start vncd              # now
sudo daemon enable vncd             # ... and at every boot
daemon log vncd                     # who came, and from where (sudo)
```

It listens on port 5900 (display 0) and shows what is on the screen,
the login screen too. Options go in `args =` in `/etc/daemons/vncd.conf`:

| Option | |
|---|---|
| `-p PORT` | another port |
| `--localhost` | only for connections from this machine: through SSH (below) |
| `--no-password` | no VNC password, and only for this machine: SSH's keys decide (below) |
| `--view-only` | everybody only watches |
| `--no-clipboard` | the clipboards stay apart |
| `--passwd FILE` | another password file |

**VNC is not encrypted.** Anyone on the way can read the picture and what
you type, and a VNC password is at most 8 characters. Beyond a network you
trust, go through SSH.

What it does against guessing: after 5 wrong passwords an address is
refused for 10 minutes; at most 4 connections may be logging in, for 30 s
each; 8 viewers at once. While LeptOS asks for a password, viewers see a
notice in place of the prompt, but can answer it.

Characters are typed on whatever layout the session has, so the viewer's
keyboard need not be the same. One that the layout lacks is not typed.

## Through SSH, with a key instead of a password

SSH encrypts everything and lets in whoever has a key. The viewer does it
itself when the server's name has a user, `jack@box`; it needs the Dropbear
pack (`ports/dropbear`) beside it, and an SSH server where the VNC server
runs. Once, on the viewer's side:

```sh
/apps/dropbear/bin/dropbearkey -t ed25519 -f ~/.ssh/id_dropbear
```

Add the `ssh-ed25519 ...` line it prints to `~/.ssh/authorized_keys` of
the user there. Then, in the viewer's form or as arguments:

```sh
/apps/vncview/bin/vncview jack@box           # or jack@box:1, jack@box::5901
/apps/vncview/bin/vncview jack@box/2222:1    # its SSH is on port 2222
/apps/vncview/bin/vncview --key ~/.ssh/work jack@box
```

- **A new server's key** is shown the first time: compare the fingerprint
  with the server's (`dropbearkey -y -f`, `ssh-keygen -lf` on its host key)
  before you trust it. It is then kept in `~/.ssh/known_hosts`, and a server
  that has another one later is refused.
- **Keys** are Dropbear's files, without a passphrase (Dropbear has none).
  `dropbearconvert openssh dropbear OLD NEW` converts one of OpenSSH's.
- **Only keys:** the viewer does not offer SSH passwords.

If LeptOS is the server, give `vncd` one of these in `args =`:

- `--localhost`: only through SSH, and the VNC password is asked as well;
- `--no-password`: only through SSH, and its key is enough. **Every user and
  program on that machine can then see and use the screen**, so it is for a
  machine where you trust them all.

Other viewers go through SSH with a tunnel of `ssh`'s:

```sh
ssh -L 5900:127.0.0.1:5900 jack@leptos-device      # then: a viewer to localhost
```

## The viewer

**VNC viewer** in the desktop, or `/apps/vncview/bin/vncview [options]
[server]`. The server is `host`, `host:1` (display 1, port 5901) or
`host::5901` (the port), with `user@` before it to go through SSH. It keeps the last 10 servers in
`~/.config/vncview/recent`, with the key's file name but never a password.

A larger screen is scaled to the window. **F8** opens the menu: keys that
LeptOS keeps for itself (Ctrl+Alt+Del, Alt+Tab, Super, Print Screen, F8),
actual size (the pointer pulls the picture along), refresh, disconnect.
`--view-only`, `--actual-size`, `--key FILE`, `--passwd FILE` (made by `vncpasswd`) and
`--encodings LIST` are the options.

It has no encrypted logins of VNC's (VeNCrypt, TLS, Apple's): set the server
to plain VNC passwords and go through SSH.

## How it works on LeptOS

| VNC wants | On LeptOS |
|---|---|
| to see the screen change | nothing tells: `vncd` asks for a screenshot (`WIN_SHOT`, into shared memory) up to 30 times a second and compares tiles of 64 x 64. Only while somebody watches |
| to type a character | LeptOS takes keys' places, not characters: `keymaps.h` has what every key types on the five layouts, taken from the display server itself (`test/mkkeymaps.sh` makes it again after a new devkit) |
| input in order | buttons go through inputd, the pointer straight to the display server, and a full mailbox loses keys: `vncd` waits for the display server after each (`sys.c`) |
| to know when text is copied | clipd tells nobody: asked twice a second. LeptOS's clipboard holds 255 bytes of text; longer text is cut |
| Caps Lock | LeptOS does not say whether it is on. `vncd` leaves it to the viewer: turn it off at LeptOS itself |
| to know that the window lost the keyboard | MGF does not tell its widgets, and a held key would stay down on the server: `vncview` has its own `gfx_handle_message`, which calls libgfx's and looks on |
| a server for this machine only | netd listens on every address, whatever `bind` asks for: `vncd` looks at who calls and refuses the others |
| a tunnel | the viewer runs `dbclient -B` and talks through its pipes (`ssh.c`), so no port here is open to others. `dbclient` looks at its pipes every 20 ms, which a key or click may wait |
| pipes in `select`, `SO_ACCEPTCONN`, `getrlimit`, `sys/un.h` | not there, or slow: `leptos.patch` and `compat/` |

`leptos.patch` also changes four things that are not about LeptOS: the
login's challenge is from the kernel's random numbers; the clipboard goes
only to viewers that have logged in; a watching viewer's held button does
not lock out the others; a thread that cannot start does not end the server.

LibVNCServer is a commit of its master branch, not the release 0.9.15:
its security fixes go to master only, and the release lacks those of 2026.

## Tests

On LeptOS 2027.1 itself both packs were installed and the viewer's window
opened. **The server has not been started there, and no connection was
tried.** `test/run_host_tests.sh` comes close: `test/leptrun.c` loads
the packs' own LeptOS programs with the devkit's libraries on Linux or WSL
and passes their kernel calls to the simulator, so that the display server,
inputd and clipd are LeptOS's. The kernel, netd and the drivers are not.
In under two minutes it checks:

- the server, with a small VNC client written for this (`test/rfb.py`):
  logins and refusals, the picture and its changes, every character of all
  five layouts, 700 places of the pointer, 300 fast drags, the clipboard,
  8 viewers, nonsense from the network, the password prompt;
- the viewer in one LeptOS showing another: the picture, pixel for pixel in
  seven encodings and closely with JPEG, keyboard, mouse, clipboard, scaling, the
  menu, two different layouts, and 15 servers that misbehave;
- the viewer through SSH: the Dropbear port's own `dbclient` to this
  machine's OpenSSH server, a new, a known and a changed host key, a key
  that is refused, missing or in another format, a server that goes or never
  answers, and `vncd --no-password` refusing calls from other addresses.

Not tried: other makers' viewers and servers.
