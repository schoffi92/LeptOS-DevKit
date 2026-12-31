# Jackdaw for LeptOS

`jackdaw.lapp`: [Jackdaw](https://jackdaw-audio.net) 0.8.2, a digital audio workstation for the
keyboard, by Charlie Volow. Tracks with audio and notes, synthesizers, effects, automation, a mixdown
to WAV. It is a work in progress and has no releases: this is its source of 18 August 2026.

```sh
./build.sh          # fetch, patch, build: jackdaw.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install jackdaw.lapp
```

On LeptOS itself, `devkit install jackdaw` builds and installs it (`build-leptos.sh`, with TinyCC,
in about a minute).

`.jdaw` projects open in it from Files. From a shell, `/apps/jackdaw/bin/jackdaw` also takes a
`.wav` or `.mid` file, or a folder of WAV files.

## First steps

| Keys | |
|---|---|
| `l`, `k`, `j` | play, stop, play backwards |
| `n`, `p`; Ctrl+T | next and previous track; a new one |
| Ctrl+O, Ctrl+S | open a file, save the project |
| `i`, `o`; Shift+W | mark the beginning and the end; write what is between them to a WAV file |
| Shift+S; Shift+Q, Esc | the track's synthesizer; play it with the letter keys, and stop that |
| Shift+E | an effect on the track |

In a dialog, Enter ends typing the name and Ctrl+Enter confirms. The marks are not saved
with a project. The
[manual](https://github.com/chvolow24/jackdaw#user-manual) has the rest.

## What is missing

- **Recording from a microphone**: LeptOS's SDL has no audio input. A track can record
  Jackdaw's own output, and notes from the letter keys.
- MIDI devices: LeptOS has none.
- The link to Pure Data, which is not on LeptOS.
- The synthesizer does not cut notes when the processor is too slow (as on macOS): LeptOS has
  no clock of a thread's processor time.

## The patch

`leptos.patch`:

- complex numbers as a struct (`src/cplx.h`), because TinyCC has no `_Complex`;
- the software renderer when there is no other, and a window no larger than the screen;
- each font file read once: it was kept open once for every size, more files than a program
  may have open;
- two uses of freed memory when quitting, one of which crashed it when a name was
  being typed;
- the pack's folder for its files, and what is missing, left out.

`leptos.c` has unnamed semaphores in place of named ones, which LeptOS has not, and PortMidi's
interface with no devices. SDL_ttf 2.24.0 is in the program.

`build-leptos.sh` compiles with a corrected copy of SDL's headers. Before January 2027 they
gave TinyCC another layout of `SDL_AudioCVT` than the library has, so that a program that
converts audio overwrote its own memory.

## Tests

- `test/run_host_tests.sh`, on Linux after `build.sh`: the filters and the FFT with `cplx.h`
  against the original's, 3460 comparisons.
- In LeptOS in VirtualBox, with the pack from the PC and the program built there: a WAV file
  loaded, played (8 minutes without a break, the pack from the PC), exported, the project saved and opened
  again. The two export the same file and save the same project, bit for bit. With the one built
  there, the synthesizer played with the letter keys.

Not tried: a real computer, how it sounds there, and most of the effects.
