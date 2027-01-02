# The Software Center

The LeptOS Software Center finds, installs and updates apps, and LeptOS
itself, from *sources* the user chose. It is a pack, `software`
([examples/software](../examples/software/README.md)), with a window and a
command, `scpt` (software center package tool). Both do the same: the window
runs `scpt`. It comes with LeptOS; the installer has a box to leave it out.

- [Using it](#using-it)
- [What is checked](#what-is-checked)
- [Publishing a source](#publishing-a-source)
- [Updates of LeptOS](#updates-of-leptos)
- [Git sources](#git-sources)
- [New keys](#new-keys)
- [Formats](#formats)

## Using it

    scpt source add https://example.org/leptos/ RWQ...    # a source, and its key
    scpt search chess
    scpt install chess            # an app, in /apps/chess
    scpt install --local fd       # or its files, in /usr/local
    scpt updates                  # what is newer: apps, git sources, LeptOS
    scpt upgrade                  # the apps
    scpt system                   # LeptOS
    scpt undo chess               # back to the version before
    scpt remove chess

`scpt` alone lists every command. LeptOS's own source, `leptos`
(<https://leptos.schoffi.hu/>), is there from the start. `-y` does
not ask; the system still asks for the password of a user in `wheel`.

`--local` is for apps whose manifest says `"system": true`
([manifest.md](manifest.md)): their files work in `/usr/local` too. A file of
another app there, or one you made, is never replaced. A file in `etc/` that
you changed stays; the new one is put beside it as `.new`.

`undo` goes back one version; an upgrade that failed does not count. An app
that you removed with `pkg` or the App Manager stays away: `upgrade` does not
bring it back. A library is not removed while a program in `/usr/local`, or
another app, needs it.

The password prompt says what is about to be done (`software-root install
chess ...`, `software-root remove chess ...`); `software-root` refuses if that
is not what it was given. Stop in the window ends a download or a build; what
root has begun is finished.

By itself it never looks for updates, unless you choose so on the Sources
page: never, every day, or every Monday (if the computer was off then, when it
is on again; if no source can be reached, it tries again every half hour).
`software-check` then gets the lists anew and shows a
notification if something is newer; it installs nothing. The choice is the word
`daily` or `monday` in `~/.config/software-check`. The session starts it
(`/etc/session`); a session of your own, `~/.session`, needs the line
`/apps/software/bin/software-check`.

## What is checked

- The list of a source, `index.json`, is signed with the source's app key.
  Its signature names the source and a number that only grows, so nobody can
  give you another source's list or an old one; and it is good for a limited
  time.
- A pack must be the very file the list names (SHA-256), and be signed by the
  key of its own source. Keys in `/etc/pkg/keys` do not count here, and one
  source cannot update or replace an app of another.
- An update of LeptOS must be signed with the source's *system* key, another
  one than for apps. A source without it cannot offer any.
- Apps that came with LeptOS, or that you installed with `pkg`, are listed
  and updated too, if the key of one of your sources signed them; they are
  that source's then. Of any other app it says that it is not the Software
  Center's.
- Addresses are https (http only on 127.0.0.1, for trying out).

Downloading, reading and building are done as the user. Only `software-root`
runs as root. It copies what it is given to a folder of its own, checks all
of the above again there, and only then installs; it never runs a program
that came from a source. A set-user-ID bit is dropped in `/usr/local`.

This says who made an app, not that it is good: an app has all the rights of
the user who starts it. Add only sources you trust.

## Publishing a source

A source is a folder on any web server (GitHub Pages, say):

    repo.json                 what the source is; stays at home
    packs/2027.1/NAME.lapp    the apps, by the oldest LeptOS they run on
    info/NAME.json            more about one, if wanted
    patches/2027.1/*.lpatch   updates of LeptOS, if wanted, by the version
                              they are put on
    index.json, index.json.minisig        made by mkrepo

1. Make a key without a password. It is the source's identity: keep it safe,
   never in the folder.

       minisign -G -W -s ~/keys/app.key -p ~/keys/app.pub

2. Write `repo.json`. `id` is up to 31 of a-z, 0-9 and `-`; `days` is how
   long a list is good (90).

       { "id": "example", "title": "Example apps", "days": 90,
         "app_key": "/home/ann/keys/app.key",
         "app_pub": "/home/ann/keys/app.pub" }

   `"needs_os": "2027.1"` is the oldest LeptOS the apps run on: an older one
   shows them, but does not install them or announce their updates.
   Apps made for 2027.1 run on every later 2027.x.

3. Build the packs with that key: `make lapp PACK_KEY=~/keys/app.key`.
4. `info/NAME.json`, each part optional (`needs_os` here is for this app, in
   place of the source's):

       { "category": "Games", "changes": "Two new levels.",
         "needs_os": "2027.1", "icon": "pics/icon.png",
         "screenshots": [ "pics/one.png" ] }

5. `mkrepo FOLDER` checks everything, then writes and signs the list. Upload
   the folder. Do so again for each change, and before the list's time is
   over.

### For several versions of LeptOS

Apps made for 2027.1 run on every later 2027.x; on 2028.1 they may not. So an
app can be in several folders, `packs/2027.1/game.lapp` and
`packs/2028.1/game.lapp`, and each LeptOS gets its own: of those that run on
it, the one in the newest folder. Give the newer one a higher version as well,
so that it comes as an update when LeptOS itself was updated. What `info/`
says of one alone is in `info/2028.1/game.json`.

An app from another year's folder is offered with a warning that it may not
run. If it is known not to, `"last_os": "2027"` in `info/NAME.json` says so (the
last LeptOS it runs on, `2027` for all of that year's): later ones do not
install it.

The folders may be left out (`packs/NAME.lapp`); then `needs_os` is as said
above. With `packs_url` every file needs a name of its own.

`mkrepo` is in the pack (`/apps/software/bin/mkrepo`); on Linux, `make host`
in `examples/software` makes `host-mkrepo` (it needs cJSON and zlib, and
`minisign` to sign).

If the packs are elsewhere than the list, in a GitHub release for instance,
`"packs_url": "https://github.com/ann/apps/releases/download/v1/"` in
`repo.json` says where; `"patches_url"` does so for patches.

Tell people the address and the public key (the second line of `app.pub`).
Give the key in another place than the address too, if you can.

## Updates of LeptOS

Made in LeptOS's own sources (`make patch`, `docs/patching.md` there), signed
with the patch key. Corrections of 2027.1 are 2027.1a, 2027.1b and so on,
each a patch from the one before; then 2027.2 from the last of them. A patch
says what it is for: `security`, `fix` or `other`; security updates are shown
first. Put them into `patches/2027.1/`, the folder of the version they are put
on (their "from"), and into `repo.json`:

    "system_pub": "/home/ann/keys/system.pub"

`scpt system` goes to the newest version, step by step; `scpt system
--patches` stays with this release. `lpatch rollback` undoes the last one.

## Git sources

    scpt source add-git tool https://example.org/tool.git --branch main
    scpt source add-git tool https://example.org/tool.git --tags 'v*' --ssh-key tool.pub
    scpt updates                  # says how many commits are new
    scpt log tool                 # which
    scpt build tool               # builds and installs it

The repository is built on this computer, as the user: `leptos.json` says how
(as for `devkit`), else `make`, then `make install` with `DESTDIR` and
`PREFIX=/usr/local`. What that puts there is shown and then installed into
`/usr/local`. Files outside of it, or links leading out of it, stop it.
`--branch` follows a branch, `--tag` one tag, `--tags` the newest that fits.
Of `v2.0-beta`, `v2.0-rc1` and `v2.0` the last is the newest; `v2.1-rc1` is
newer than `v2.0`, and fits `v*`.
If a branch was rewritten or a tag moved, it stops and says so.

Without `--ssh-key` nothing but the address says whose it is. With it, only
commits or tags signed with that SSH key are built.

## New keys

`mkrepo --new-key app new.key new.pub FOLDER` (or `system`) writes
`app-key.new`, signed with the old key, and changes `repo.json`. Then sign
the packs with the new key, run `mkrepo FOLDER` and upload. Users get the new
key with `scpt source new-key NAME`; it is never taken without asking. If the
old key was stolen, this is no help: tell people to remove the source and add
it anew.

## Formats

`index.json`; its signature's trusted comment is `leptos-index ID SERIAL`:

| Key | What |
|---|---|
| `format` | 1 |
| `id`, `title` | the source |
| `serial` | grows with every list |
| `created`, `expires` | Unix seconds |
| `system_key` | the system key, if there is one |
| `packs_url`, `patches_url` | where the files are, if not beside the list |
| `apps` | name, version, title, description, company, category, changes, `needs`, `needs_os`, `last_os`, `system`, file, size, sha256, icon, screenshots |
| `updates` | from, to, kind, title, file, size, sha256, restart |

On the user's computer:

| Path | What |
|---|---|
| `/etc/software/sources/ID.conf` | a source: `key = value` lines |
| `/var/lib/software/installed/NAME.json` | what is installed, from where, with every file's SHA-256 |
| `/var/lib/software/previous/` | the version before, for `undo` |
| `/var/lib/software/serial/ID` | the newest list seen |
| `~/.cache/software/` | downloaded lists, packs and repositories; may be deleted |
