# LeptOS SACL

SoftwareAudioCardLayer: a software sound card for LeptOS, in C. It is free
software; its parts have different licences (see [Licences](#licences)).

**It is not a sound card yet.** That needs a way to register one with
LeptOS's `audiod`, which there is not so far. What is here: fourteen pedals,
the board that runs them (`src/board.h`), a window to use them in, and how
effects and pedals are made (`include/sacl_effect.h` and the file types
below, still open to change).

```sh
examples/sacl/build.sh          # on Linux or WSL: sacl.lapp and the pedals
examples/sacl/build.sh test     # and their tests, here and in the simulator
examples/sacl/test/run_window_tests.sh      # the window's (needs ports/vnc built)
```

Not yet tried on LeptOS itself: the window has run only in the devkit's
simulator.

## The window

`sacl.lapp` shows a board as pedals in a row, from left to right as the sound
goes. "Sound file" takes a WAV file and "Play" sends it through the board to
the speakers, again and again; everything can be changed meanwhile. Without a
file it plays silence, for pedals that make sounds of their own. (What other
programs play cannot come in before `audiod` takes a software sound card.)

| | |
|---|---|
| Ctrl+E, "Add pedal" | another pedal, after the chosen one |
| drag a knob up or down; the wheel | turn it; with Shift, finely. A double click: as it was at first |
| a switch | the next choice, or a menu if there are more than two |
| the switch above a pedal, Ctrl+T | the pedal on or off |
| drag a pedal, Ctrl+Left, Ctrl+Right | its place in the row |
| Ctrl+K | what its inputs hear. Cables that skip a pedal run below the row |
| a right click | all that can be done with a pedal |
| Left, Right, Up, Down, Space, Home | from knob to knob; turn; press; as at first |
| Ctrl+O, Ctrl+S | open and save a board (File, Examples has three) |
| Ctrl+F, Ctrl+P | choose a sound file; play or stop |

A pedal that sends far too loud or invalid sound is muted, and says so in red;
a click there tries it again. So is one that crashes, or gets stuck: each
effect runs in a process of its own (`sacl-cell`), and the others play on with
what they have recorded. When one gets stuck, all sound stops for about a
fifth of a second, until it is killed. After a click it begins anew with its
settings and sound files, but what it had recorded itself is lost.

File, "Install a pedal" copies a `.saclpedal` to `~/.local/share/sacl/pedals`.
A pedal is a program and can do all that you can: install only what you trust.
A file is read whole, its first five minutes at most.

## Without the window

`boardrun` runs a pedalboard on a WAV file, and changes it at the seconds you give:

```sh
boardrun pedals boards/voice.saclboard in.wav out.wav
boardrun --show --save new.saclboard pedals boards/guitar.saclboard in.wav out.wav \
    2:eq.eq.hz4k=6 4:octave=on 6:+limiter 8:eq@0 9:-tuner
```

(`pedals` there is one folder with the `.saclpedal` files in it. The start of
`tools/boardrun.c` has all that can be changed.) `fxrun` does so with a single
effect, and changes its settings at the seconds you give:

```sh
fxrun effect.so in.wav out.wav 0:slot1=Recording 4:slot1=Active 8:slot2=Recording 12:slot2=Active
fxrun effect.so in.wav out.wav 0:file1=drums.wav 0:slot1=Active 6:save2=mine.wav
```

An effect with two inputs or outputs has `--in2 FILE` and `--out2 FILE`,
before the rest.

It ends with 3, and says why, if the sound was far too loud or no sound at
all (SACL mutes that), or if the effect was too slow.

## The pedals

| `pedals/` | |
|---|---|
| `looper` | four loops that go round together: below |
| `tuner` | shows the note, its octave, and how far off it is; "In tune" is within 3 cents (hundredths of a semitone). A can be 415 to 466 Hz. One note at a time, from A0 (27.5 Hz) up to about 3.6 kHz; pure tones were read within 1.3 cents, and strings within 0.2. Can mute the sound while you tune |
| `eq` | eight sliders, 63 Hz to 8 kHz, each 15 dB up or down, and the level |
| `compressor` | what is louder than the threshold gets quieter, so loud and quiet come closer. Ratio up to 20 : 1, make-up, and a mix with the sound as it was |
| `gate` | silence between the notes: what is quieter than the threshold is shut out |
| `delay` | echoes, 10 ms to 2 s apart, straight or from side to side. Another time does not bend their pitch |
| `limiter` | nothing gets louder than the ceiling, not one sample. It sees 1.5 ms ahead, and is that much late |
| `octave` | the notes higher or lower: by octaves and semitones, 24 semitones at most either way; the original can sound with it. Up to about 40 ms late. Made for one instrument: whole chords and drums will sound rougher |
| `forward` | sends what comes in to `audiod` as a channel of its own (Output), to a WAV file, or to both. The volume mixer shows the channel by the name you type (15 bytes at most). Each time you switch it on makes a new file, and none is written over: `take.wav`, `take-2.wav`... The pedals after it hear silence, or the same sound |
| `splitter` | one input to two outputs, A and B, each with its volume, or only one of them |
| `mixer` | two inputs to one output, each with its volume (0 to 2) and a level bar. A light shows when the two together are too loud: turn them down. The two halves of a splitter mixed at 1 are twice as loud as before; at 0.5 each, as loud |
| `boost` | Clean Boost: louder or quieter, and nothing else |
| `testbench` | makes tones and noise, and measures what comes in: to test other pedals |
| `trouble` | Troublemaker: too loud, invalid, slow, stuck or crashing on purpose, to test SACL. Not for music |

## The four-slot looper

`pedals/looper/looper4.saclpedal`. It has four memory slots. Each is

- **Inactive**: silent, but it keeps its loop;
- **Active**: its loop plays;
- **Recording**: what comes in goes into it.

The first recording sets how long the loop is (0.1 to 30 seconds): it
starts when a slot is set to Recording and ends when that slot is set to
something else. After that all four go round together, and a recording may
start anywhere: it lands where the loop is. Any number of slots can be
active, or recording, at once.

| Control | |
|---|---|
| Volume (each slot) | 0 to 1.5 times |
| Load (each slot) | puts a WAV file in the slot (8 to 32 bits, mono or stereo, any usual rate). The first sets the loop's length; later ones are repeated if they fit evenly, or else get silence after them, or are cut |
| Save (each slot) | writes the slot's loop as a 16-bit WAV file, as it was recorded: without its volume. Not while the slot is recording |
| Clear (each slot) | empties it. When the last one is emptied, the next recording sets a new length |
| Overdub | On: a recording adds to what the slot has. Off: it replaces it, as far as it goes |
| Direct | how much of the sound coming in is heard |

The light shows that a slot has a loop, the bar where in the loop it is.
It keeps loops in memory only, 22 MiB for stereo at 48 kHz.

## Effects: `.saclfx`

A ZIP file:

| | |
|---|---|
| `effect.json` | `id`, `name`, `version`, `author`, `licence`, `api` (1), `library`, `source` |
| `effect.so` | the effect, for LeptOS: `include/sacl_effect.h` |
| `src/` | its source |
| `LICENSE` | |

An effect works on the sound in place (`process`), and never waits there.
It can also have, each optional:

| | |
|---|---|
| `latency`, `tail` | how late its sound is, and how long it goes on after the input ends |
| `files` | sound files to load and save (`SACL_FILE`, `SACL_SAVE`): SACL reads and writes them, the effect only gets the sound |
| `ports` | more than one input or output |
| `text` | words as a setting (`SACL_TEXT`) |
| `send` | sound that leaves as a channel of its own, or to a file: SACL gives it to `audiod`, and writes the file |

It is code, and runs with SACL's rights: SACL is to ask before it installs
one. An effect can have any licence, closed source too: `sacl_effect.h` is
under the MIT license.

## Pedals: `.saclpedal`

A ZIP file with no code of its own:

| | |
|---|---|
| `pedal.json` | the effects in their order (`chain`), and the controls |
| `face.png` | its picture, without knobs and lights: SACL draws those |
| `effects/` | the `.saclfx` files it needs that SACL does not have (the looper's is one) |
| `LICENSE` | |

A control has its middle (`at`, in the picture's pixels), and what it is
for: `sets` a parameter, or shows a `value`, as `CHAIN_ID.PARAMETER`.
Its `type` is `knob`, `switch` (with `choices` and their `colours`),
`button`, `slider`, `light`, `meter` (with `centre`: from the middle),
`number`, `display` (a value's name, large), `entry` (words; with `files`, a file's name), `file` or
`save` (both with the endings of the `files`).

One knob can set several things: `sets` is then a list of
`{"set": ..., "from": ..., "to": ...}`, and `start` (0 to 1) is where it is
at first.

`test_tool` marks a pedal that is for testing, not for music.

## Pedalboards: `.saclboard`

`src/board.c` runs them; `boards/` has examples, and `tools/check_board.py`
checks one.

**Two ways.** A splitter's second output can go to other pedals, and a
mixer brings them back. A pedal's `in` says what is on its inputs: `split`
or `split:1` is the first output of the pedal called `split`, `split:2` the
second, `input` what comes into the board, `null` nothing. Without `in`, the
first input is the first output of the pedal before it, and others are
silent. Only pedals further up in the list can be named, so sound never goes
round in a circle, and the list is still the order they run in. What leaves
the last pedal is what leaves the board. `boards/two-ways.saclboard`:

```
        +- A ------------------------+
Splitter|                            |Mixer
        +- B - Octave Shifter - EQ --+
```

**The order.** Pedals stand in one row, and the sound goes from left to
right: that is the order of `pedals` in the file. Inside a pedal it goes
through the effects in the order of its `chain`. You move a pedal by
dragging it. The order matters: with the equalizer before the looper, the
loop is recorded with its sound; after it, the loop is recorded clean.

**The ends.** Left is where the sound comes from, right where it goes. Each
program, and an input once LeptOS has one, can have its own board. Which
board belongs to what is in SACL's own settings, not in the board: so a
board can be given to someone else.

**The file** is JSON, with no code and no pedals in it:

| | |
|---|---|
| `format`, `kind`, `name` | 1, `board`, and what you call it |
| `pedals` | the pedals, in their order. For each: |
| `id` | its own name on this board: a pedal can be there more than once |
| `pedal`, `version` | which pedal, and the version it was saved with |
| `on` | false: the sound passes it unchanged |
| `in` | what is on its inputs, if not simply the pedal before it |
| `settings` | `CHAIN_ID.PARAMETER`: a number, a choice's name, or words. What is not there is as the effect has it at first |

**What it keeps to:**

- Moving, adding, removing or switching a pedal fades the sound out and in,
  5 ms each, so that it does not click. The other pedals keep their loops and settings.
- A pedal that is off keeps its place, settings and loops, and is not run.
  A file it was writing is completed, and its channel closed.
- Opening a board never starts a recording: settings marked `SACL_LIVE`
  (the looper's slots, Forward) are not kept, and are off at first.
- Loops are not in the board. (SACL's window is to ask before it closes one
  with loops that are not saved.)
- A pedal that is not installed keeps its place and settings, marked as
  missing, and the sound passes it. Settings that are not valid are left
  out, and it says which.
- A pedal that gives invalid numbers or far too much sound, or is too slow
  while the board is heard live, is silent until it is told to go on. One
  that is stuck or crashes is silent as well, where effects run in processes
  of their own: in the window, and with `boardrun --cells`.
- 32 pedals at most.
- Where two ways meet, SACL delays the one that is early, by what the
  effects say of their `latency`. (The octave shifter says none: it is up to
  40 ms late, but not steadily.)
- With a pedal off, each of its outputs gets the input of that number, or
  its last input: a splitter sends both ways, a mixer lets the first through.

## Licences

| | |
|---|---|
| the engine: `src/`, `tools/cell.c` (`sacl-cell`) | GNU LGPL 2.1 (`LICENSE.LGPL`) |
| `include/sacl_effect.h` | MIT (the text is in it) |
| the rest: the window, the tools, the tests, the pedals | GNU GPL 2 (`LICENSE`) |

The LGPL is there so that other programs, such as a DAW, can use the engine,
also those that are sold and closed. Such a program has the engine as a
shared library, linked to it or opened with `dlopen`. Its makers say that
SACL is in use and under the LGPL, give its licence and its source with any
changes, and let people put a changed library in its place. What is copied
out of the engine into another program stays under the LGPL. This is a
summary; the licence is what counts. (There is no ready-made shared library
yet.)

The pedals here are under the GPL. A closed program must not load them into
itself: it calls `sacl_shelf_cells()`, and each effect runs in `sacl-cell`, a
program of its own.

A change to a file here comes under that file's licence.

## Files

| | |
|---|---|
| `include/sacl_effect.h` | what an effect is, in C |
| `src/board.c` | a pedalboard that runs, and can be changed meanwhile |
| `src/shelf.c` | finds and loads the pedals of a folder |
| `src/effect.c` | opens an effect's library, and checks it |
| `src/cell.c`, `tools/cell.c` | an effect in a process of its own: SACL's side, and the program in it |
| `src/wire.c` | calls between the two |
| `src/pack.c`, `src/json.c` | read the packs, and read and write JSON |
| `src/guard.c` | mutes an effect gone wrong |
| `src/wav.c` | reads and writes WAV files |
| `src/record.c` | writes what comes to a WAV file, never over another |
| `src/out.c` | a named channel of `audiod`'s |
| `app/sacl.c`, `app/draw.c` | the window; smooth round shapes |
| `app/player.c` | a sound file through the board to `audiod` |
| `pedals/NAME/` | a pedal: its effect in C, `effect.json`, `pedal.json`, `face.png` |
| `tools/boardrun.c` | runs a pedalboard on a WAV file |
| `tools/fxrun.c` | runs an effect on a WAV file |
| `tools/pack_pedal.py` | checks a pedal against its effect, and packs both |
| `tools/make_face.py` | draws `face.png` from `pedal.json` |
| `tools/check_board.py` | checks a board against the pedals |
| `boards/` | three examples |
| `test/` | the tests |

Not tested on LeptOS itself yet, nor heard by anyone: the tests measure. The simulator cannot open a library while
a program runs, so there `fxrun`, `boardrun` and `sacl-cell` are linked with the effects
from the pedals. It has no file and message dialogs either: `test/dialogs.c`
answers for them.
