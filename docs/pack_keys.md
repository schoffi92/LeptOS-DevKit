# Pack keys

Every `.lapp` the build makes is signed, and `pkg install` takes only
packs signed by a key the system trusts. This page covers the keys: where
they are, how to use your own, and how to trust more. How the signature
works is in `signing.md`, "Signed packages".

## The two halves

| | Where | What it does |
|---|---|---|
| Secret key | `~/.config/leptos/pack.key` on the build machine (WSL home), mode 600 | `mkpack` signs each pack with it |
| Public key | `/etc/pkg/keys/build.pub` on the LeptOS drive | `pkg install` checks signatures with it |

Both are ordinary minisign keys. The first build that finds no secret key
makes one (`tools/mkpack/packkey.c`), and every build puts the matching
public key on the drive. Nothing needs setting up.

The secret key has no password, because the build cannot stop to ask for
one. Keep it out of the repository and back it up.

## Using your own key

Make a minisign key without a password:

```
minisign -G -W -s ~/keys/leptos-pack.key -p ~/keys/leptos-pack.pub
```

If a key has a password, `minisign -C -W -s <key>` removes it; `mkpack`
refuses keys with passwords. Then either copy the key over the default:

```
cp ~/keys/leptos-pack.key ~/.config/leptos/pack.key
chmod 600 ~/.config/leptos/pack.key
```

or name it for one build:

```
make PACK_KEY=~/keys/leptos-pack.key
```

The build signs every pack with it and writes its public key into
`/etc/pkg/keys/build.pub`. The drive is rebuilt when the key changes.

## Trusting more keys

On a running LeptOS, root copies a minisign public key into
`/etc/pkg/keys/`. Any name ending in `.pub` works:

```
cp friend.pub /etc/pkg/keys/friend.pub
```

Deleting the file takes the trust away again. The `devkit` command
(`devkit-ports.md`) makes a key for the packs you build on LeptOS and
installs it there as `local-<user>.pub`.

## Checking

```
pkg keys                  # the trusted keys and their ids
pkg verify app.lapp       # whether a pack is signed, and by which key
```

`pkg install` refuses a pack that is unsigned, signed by an unknown key,
has a bad signature, was signed for another pack, or whose contents do not
match `SHA256SUMS`. The reason goes to the system log and the exit code,
and the App Manager shows it. As root, `pkg install
--allow-untrusted` installs an unsigned pack or one from an unknown key,
with a warning.

## Keep in mind

- **If the secret key is lost**, the next build makes a new one, and a
  system built with it refuses packs signed with the old one. Copy the
  old `.pub` into `/etc/pkg/keys/` to accept them again.
- **Signatures are checked only by `pkg install`.** Installed apps keep
  working after a key change, and starting an app costs nothing extra.
- **The public key can be shared freely; the secret key never.**
