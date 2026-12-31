# Schism Tracker for LeptOS

`schism.lapp`: [Schism Tracker](https://schismtracker.org) 20261217, a free remake of Impulse
Tracker. It makes music from samples and patterns, plays and writes IT, XM, S3M and MOD songs
and others, and writes WAV files. The pack is called `schism` because a pack's name has at
most ten characters.

```sh
./build.sh          # fetch, build: schism.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install schism.lapp
```

On LeptOS itself, `devkit install schismtracker` builds and installs it (`build-leptos.sh`, with
TinyCC, in under a minute).

Start it from the desktop. F1 is the help, F9 loads a song, F5 plays, F8 stops, F2 is the pattern editor.
Settings are in `~/.config/schism`.

A song to a WAV file without a window:

```sh
/apps/schism/bin/schismtracker --headless --diskwrite=/home/jack/song.wav song.it
```

The WAV file's name needs its whole path: a name alone goes to the folder for modules in the
settings.

## What is different

- No MIDI: LeptOS has no MIDI devices, and Schism's MIDI over the network needs multicast
  groups, which LeptOS cannot join.
- Samples in MP3, Ogg and other formats are read with LeptOS's FFmpeg. FLAC is not: Schism
  leaves it to libFLAC, which LeptOS does not have, and takes such a file for raw data. Make it a WAV first:
  `ffmpeg -i a.flac a.wav`.
- Built on LeptOS, the mixer does without SSE and AVX.

There is no patch: Schism's SDL 2 and POSIX parts work as they are. `utf8proc` 2.12.0, which
it needs for names in Unicode, is in the program.

## Tests

In LeptOS in VirtualBox, with the pack from the PC and the one built there:

- the song of `test/mksong.py` written to WAV: the two files are the same, bit for bit;
- it plays in the window; notes entered with the keyboard, saved; an MP3 and an Ogg file loaded as samples
  (the pack built there).

Not tried: a real computer, and how it sounds there.

## Files

- `config-leptos.h`, `sources-leptos.txt`: what `configure` and `make` find on the PC, for
  `build-leptos.sh` (`../mk-leptos.sh schismtracker` makes the first again after `build.sh`).
