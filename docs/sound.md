# Sound and the volume mixer

LeptOS plays sound through one service, **audiod**. Every program that
makes sound opens a *stream* to it; audiod mixes the streams and hands the
mix to the driver of the sound card (AC'97, Intel HD Audio, Sound
Blaster 16 or USB; with no card, a null driver plays it to nowhere at the right
pace). How loud each thing is heard is set in three places, and this page
is mostly about the two that belong to the user: the **master volume** and
the **app volumes**, set in the tray's volume popup and in the **volume
mixer**, `volumemixerdlg`.

One card plays at a time. A USB card or headset (`docs/usb.md`) takes over
from the built-in one as soon as it is plugged in, and the built-in one goes
on when it is pulled out; programs notice nothing. The driver that is not in
use plays silence and waits for audiod's `AUDIO_MSG_ATTACH`. The null driver
(`audnull`) always waits too: if the last card goes, or its driver ends, it
takes over, and programs that play go on. A PC may have several HD Audio
controllers (up to 4 are started) and codecs; one that only feeds a monitor
(HDMI, DisplayPort) or S/PDIF is passed over.

## How loud: three volumes

```
what is heard = sample  x  stream volume  x  app volume  x  master volume
```

All three run from 0 to 256, where 256 (`AUDIO_VOLUME_UNITY`) leaves the
sound unchanged; a volume of 128 is half the amplitude.

| Volume | Whose | Set by |
|---|---|---|
| stream | the program's own, for one stream | the program (`audio_set_volume`, Lua `s:volume(v)`, `play -v`) |
| app | the user's, for every stream of one name | the volume mixer |
| master | the user's, for everything | the tray's popup, or the mixer's top row |

**Apps are stream names.** A program names its stream when it opens it
(`audio_open(&s, rate, channels, "doom")`), and the volume mixer tells
apps apart by that name. An app volume scales every stream of its name:
the ones open now and the ones opened later, so a volume can be set before
the program starts. Names in use:

| Name | Who |
|---|---|
| `doom`, `doom-music` | Doom's sound effects and its music: two rows, so the music can be turned down on its own |
| `leptgp` | LeptOS GP: menu music, engine and effects |
| `jukebox` | the Jukebox music player (`docs/jukebox.md`) |
| `play` | the `play` command (WAV, MP3, FLAC, Ogg Vorbis), and so the login and logout sound |
| `lua` | a Lua script's `audio.open` without a name of its own |
| `tone` | Lua's `audio.tone` beeps |

A name is up to 15 characters (`AUDIO_NAME_MAX` 16 with its 0). audiod
keeps app volumes for up to 32 names (`AUDIO_APPS_MAX`); setting one back
to 256 forgets it, which frees its place.

Volumes are applied while mixing, in float samples (-1.0 to 1.0): each
stream sample is multiplied by its stream and app volume, the streams are
added up, the sum is multiplied by the master, and the result is rounded
and clamped to 16 bits, once, at the card. Nothing is done to the samples a
program writes into its ring.

## The audio graph

Inside audiod the sound goes through a graph (`src/user/lib/audiograph.c`):
*nodes* with input and output ports, and *links* from an output to an
input. A port carries one channel. An output may feed many inputs, and the
outputs linked to one input are added up. audiod runs all nodes once per
block (256 frames, 5 ms at 48 kHz), each after the nodes it hears; a link
that would close a loop is refused.

Two nodes are audiod's own, linked left to left and right to right; a third,
`Microphone`, is there if the card can record (below):

| Node | What it does |
|---|---|
| `Programs` | resamples all streams to the card's rate, applies their volumes, adds them up |
| the card, named after its driver | applies the master volume and the speaker protection, and writes 16-bit samples for the driver |

The card's node is there while its driver is attached; its links are kept
for the next one. It has two outputs as well: what comes to it, before the
volume, for whoever wants to listen.

**Nodes of programs.** A program may add nodes of its own (4 at most, 16 in
the system): a software sound card, an effect, a recorder. Each has up to 32
inputs and 32 outputs, float samples at the card's rate, in memory shared
between audiod and that program only. For every block audiod fills in the
inputs, sends a message, and takes the outputs when the next block is due.
So each such node adds one block of delay. The sound of a node before it can
be heard raw and through an effect at once: link the one output to two
inputs.

A node that is not done in time is silent for that block and counted late;
the others play on. audiod waits for it only while the card has enough to
play ("In time", below). A node goes when its program ends. If it was all
that one of the card's inputs heard, `Programs` is linked to that input
again, so an effect that crashes does not take the sound with it.

A card used both before and after another program must be two nodes, one per
direction, or the links would form a loop.

**Block times.** Each block carries its number, the number of its first
frame since audiod started, and the time (`sys_clock`) at which that frame
is heard. The frame numbers are exact. The time does not count what the
driver itself holds, some tens of milliseconds.

**The transport** is shared by programs that play together: playing or
stopped, the position in frames, the tempo. Every block carries it as it is
at its first frame, and a change counts from the next block on.

**Who may.** Members of the group `audio` may add nodes, change links and
move the transport; everybody may look. A member may link their own nodes
and audiod's own, not those of another user's; root may link all of them
(`src/user/lib/audiorule.c`). `jack` is a member, and so is the first
account made on a system without any. A change counts within ten seconds.

    sudo usermod -s NAME          NAME may (-S: may not)
    soundctl nodes                nodes, links, delays, late blocks
    soundctl top                  how long each node works, and what was late
    soundctl link Programs MyFx   by name or number; NAME:PORT for one port
    soundctl unlink Programs ac97
    soundctl transport play       stop, rewind, tempo 120

**In time.** The sound's threads are *urgent* (docs/smp.md, "Urgent
threads"): the driver first, then audiod, then the thread of each node that
waits for blocks in a call, as libsound's do. They run at once when a block
is due, however busy the computer is. A node gets this from audiod, and loses
it when it goes; the kernel's limits keep an effect that never stops from
taking the computer with it.

audiod keeps a little sound ready for the driver, and no more, because all of
it is delay. How much depends on the driver: audiod watches how many frames it
takes at once and keeps twice that ready, and a block. It starts with half the
ring (43 ms at 48 kHz), and comes down after a second. If the card runs dry
all the same, one block more is kept from then on, until the driver starts
again. Emulated cards take their sound in lumps, so there it stays near 40 ms,
and near 70 ms once the driver has changed to longer buffers (below).

A node whose function waits for another process in every block, such as one it
lets an effect run in, names that process with `lsound_helper(node, pid)`: it is
then as urgent as the node's thread, until the node goes or the process ends. It
must be the same user's. Otherwise it would wait its turn behind busy programs,
and the node with it.

The drivers do not rely on interrupts alone: when none came for 10 ms, they
look at the card themselves. If that happens often and the card falls behind
the clock, they say so in the log and use longer buffers from then on (32 ms instead of
5 ms). VirtualBox may hold a card's interrupts back while the guest's
processor is busy.

`soundctl top` shows it, anew every second (`soundctl top once`: one time):

    blocks of 5.3 ms, 37.3 ms kept ready, 0 dropouts

    NODE               TIME   MOST    LATE         LAST
    audiod               5%    11%
    My Effect           19%    24%       1      12 s ago

          12 s ago  My Effect was late

`TIME` is how long the node worked on a block, on average over the last
second, and `MOST` the longest, both in per cent of the time a block lasts.
The time counts from the block's arrival to its end, so waiting for a
processor is in it. Below are the last 16 events: a node that was late (only
the first block of several in a row), or the card having nothing to play, a
*dropout*, which can be heard. Programs get the same from `lsound_top()`.

**The patch window** (`patchbay`, "Sound Links" in Settings) shows the graph:
a box for each node, inputs on its left and outputs on its right, a cable for
each link.

| To | Do |
|---|---|
| link | drag from an output to an input, or the other way round; or Ctrl+L, which can link all ports at once |
| take a link away | click the cable and press Delete, or right-click it |
| choose a cable with the keys | the arrow keys |
| see a node's ports, delay and late blocks | hold the mouse over it |
| move a box | drag it (View, Arrange puts all back) |

Links made in this window are remembered by name, in
`$LOCALAPPDATA/soundlinks` (`~/.config/soundlinks`). When a program comes
back, the tray makes its links again, a second or two after its node appears:

    link=Programs:0:My Effect:0
    link=My Effect:0:@card:0

`@card` is the card, whatever its driver. What is remembered is always what
an input hears. So if `My Effect` then plays to an input that also hears
`Programs`, and that was not so when it was remembered, the direct link goes.
While the effect is not running, `Programs` stays linked to the card.

Not remembered: links made with `soundctl` or by programs themselves, inputs
that hear nothing, and inputs of a node without outputs, such as `record`,
which says itself what it hears. "Forget Remembered Links..." deletes the
file.

**Recording: `record`** writes sound to a WAV file, until Ctrl+C or for a
time:

    record song.wav                      what is heard, whatever the volume
    record -d 60 -b 24 song.wav          one minute, 24 bits a sample
    record --from Programs song.wav      any node with outputs, all of them
    record --from MyCard:2 left.wav      or one

`-b` takes 16, 24 or 32 (float); `-f` replaces a file that is there. A block
the computer was too slow for is silence in the file, so the rest stays in
its place, and `record` says how much that was. The file can be played even
if `record` was killed: its header is brought up to date every two seconds.

**The microphone** is the node `Microphone`, two outputs, with the AC'97 and
HD Audio drivers (Sound Blaster 16 has none). Nothing is linked to it by
itself. Record it, hear it, or send it through an effect first:

    record --from Microphone voice.wav
    soundctl link Microphone MyFx

The card records only while a link leads from the node: when nobody listens,
the hardware is off. audiod's log says when it goes on and off. The HD Audio
driver takes a built-in microphone first, then a microphone socket, then line
in, with all amplifiers at 0 dB; AC'97 adds 12 dB. The sound waits a little
in audiod, because driver and graph do not work at the same moment; audiod
learns how much is needed in the first tenth of a second (`soundctl nodes`
shows the delay, and `late`: blocks the driver had nothing for). In a virtual machine
the host must let the guest record (VirtualBox: Settings, Audio, Enable Audio
Input).

Linked to the card straight, a microphone near the speakers howls.

Programs made with SDL 2 record through the graph as well, from the
microphone, what is heard, or any node (`docs/sdl2.md`, "Recording").

**Nobody listens unseen.** While a program's node hears anything, the tray
shows its name, `hears: record`, or how many there are. The microphone comes
first: `mic: record`, or `mic: on` if it goes to the speakers only. Effects
count too: what hears a sound could also keep it.

**In a program: libsound** (`/lib/libsound.so`, `<lsound.h>`). A program
gives a function, and the library calls it for every block, in a thread of
its own:

```c
#include <lsound.h>

static void quieter(const struct lsound_block *b, void *ud)
{
    for (unsigned c = 0; c < 2; c++)
        for (uint32_t i = 0; i < b->frames; i++)
            b->out[c][i] = b->in[c][i] / 2;
}

lsound *l = lsound_open("Quieter", 2, 2, 0, quieter, NULL);   /* 2 in, 2 out */
```

| Function | What it does |
|---|---|
| `lsound_helper(node, pid)` | a process the node waits for is urgent, too ("In time") |
| `lsound_open(name, ins, outs, delay, fn, ud)` | a node; NULL with `errno` (`EPERM`: not in the group `audio`) |
| `lsound_close(l)` | it goes, with its links; then `fn` runs no more |
| `lsound_id(l)` | its number, for links |
| `lsound_lost(l)` | 1: audiod has ended, and the node with it; close it, open another |
| `lsound_graph(&g)`, `lsound_find(&g, name)`, `lsound_card(&g)` | all nodes and links; a node's number by name; the card's |
| `lsound_link(from, out, to, in)`, `lsound_unlink(...)` | links |
| `lsound_transport(command, value, &now)` | the transport |
| `lsound_top(&t)` | how long every node works, and what was late |

`struct lsound_block` has the samples (`in[port][frame]`,
`out[port][frame]`), `frames`, `rate`, `frame`, `time` and `transport`. The
function must be quick and must not wait: no files, no printing. The
program's windows, messages and signals are not touched: the library waits
in a call to audiod, not for messages.

The devkit's template `c-soundcard` is a whole sound card: it takes in what
programs play and gives it out raw and with an echo.

    lapp-new c-soundcard mycard "My Card"

Its example `netsound` sends sound to another computer, or plays what one
sends (RTP), and keeps the two computers' clocks together.

Native programs in the system use `src/user/lib/audionode.h`, with messages
(`nodetest`) or calls.

`make audiograph-check`, `make audiorule-check` and `make echo-check` test
the graph, the rule and the template's echo on the build machine, `make
audiopatch-check` the remembered links and `make cables-check` which cable is
under the mouse. At boot `lsoundtest` tests the library and `canvastest` the
patch window's picture.

## Speaker protection

The last thing the sound goes through before the card keeps a program, a
broken effect or a bad file from feeding a speaker what may damage it. It is
on unless root switches it off.

| Stage | What it does |
|---|---|
| Faults | samples that are no numbers, or absurdly large, become silence (with the protection off too) |
| Filter | takes out what is below 20 Hz, a constant level above all: nobody hears it, but it heats the coil |
| Peak limiter | turns a moment that is too loud down as a whole, so that no sample leaves above -1 dB |
| Loudness | sound louder than -6 dB (RMS) for seconds, such as a test tone at full volume, is turned down to that; music is not as loud for long |
| Fade-in | a tenth of a second when the card comes, against a thump |

`soundctl` shows whether it is on; root switches it:

    soundctl                      the card, the volume, the protection
    sudo soundctl protect off     for measuring, say
    sudo soundctl protect on

The choice is kept in `/etc/audio.conf` (`protect off`), which audiod reads
when it starts. Without the file, or with one that makes no sense, the
protection is on. audiod's log says when it is switched. While it is off,
the volume popup's title is an orange `Volume !`, and the volume mixer says
so at the bottom.

It sees the samples only. How far the amplifier is turned up and what the
speaker can take it does not know, so it cannot promise that every speaker
survives. The peak that `audio_get_info` tells is measured before it.

`make speaker-check` tests it on the build machine.

## The tray's volume popup

The tray at the right of the top strip shows `vol 75%`. Clicking it opens
a small popup:

- a slider for the master volume (drag it, or Up/Down for 5% steps);
- **Mute** (or `M`), which remembers the volume and gives it back;
- **Mixer...**, which starts the volume mixer (one at a time: a second
  click while it is open does nothing);
- Esc, a second click on the tray, or clicking elsewhere closes it.

The master volume is saved for the user when the popup closes, if it
changed.

## The volume mixer

`/bin/volumemixerdlg` opens from the popup's **Mixer...** button, or from a
Terminal:

```
volumemixerdlg
```

The top row is the master volume; below a rule come the apps, in
alphabetical order. Each row has a slider, the volume in per cent, a level
meter and a **Mute** button. The list holds every name that is playing now
or has a volume of its own; one that is not playing stays in the list,
dimmed, so it can be set before it starts. Eight app rows show at a time;
more scroll. The list and meters refresh ten times a second.

| Key | What |
|---|---|
| Up, Down | choose a row (the chosen row has an outline) |
| Left, Right | 5% down or up, landing on a whole 5% |
| Home, End | 0% and 100% |
| `M` | mute the row, or unmute it to the volume it had |
| Esc | close |

With the mouse: drag a slider, or click the Mute buttons.

There is no OK button: a change is heard at once and saved at once (a
keypress, or the release of a dragged slider), so closing never loses
anything.

**The meters** show each app's loudest sample since the last refresh, as
it is in the final mix: after its stream volume, its app volume and the
master. The scale is in decibels, so quiet sounds still move it, and the
bar falls back slowly.

## The saved volumes

Each user's volumes are kept in `$LOCALAPPDATA/volumemixer`, or
`~/.config/volumemixer` when the session did not set `LOCALAPPDATA`. It is
a text file of `key=value` lines:

```
# Volumes (written by the tray and the volume mixer).
master=192
app.doom-music=128
app.play=205
```

`master=` is the master volume and `app.NAME=` an app volume, each 0..256.
An app at 256 is not written: the file holds only what the user changed.
Lines it does not know are ignored, and dropped the next time the file is
written.

**At login** the tray applies the file once audiod answers (and again if
audiod is restarted): it first
resets every app volume and the master to 256 (so nothing is left over
from the last user's session), then sets the master and each app from the
file. A missing file means everything at 256. The tray saves the master;
the mixer saves the master and the apps. Both change only the value they
set: they read the file, change it and write it back
(`volumes_save_master`, `volumes_save_app`).

## For programs

**Playing sound.** Open a stream with a good name: it is the name the user
sees in the mixer. A program with two kinds of sound the user may want to
balance (effects and music) should open two streams with two names, as
Doom does. Use the stream volume for the program's own fades and settings,
never to undo what the user set.

In C (`src/user/lib/audio.h`):

```c
struct audio_stream s;
if (audio_open(&s, 22050, 1, "mygame") == 0) {   /* rate, channels, name */
    audio_write(&s, frames, count);              /* waits while the ring is full */
    audio_set_volume(&s, 192);                   /* the stream volume */
    audio_close(&s);
}
```

In Lua (the `audio` module):

```lua
local audio = require "audio"
local s = audio.open(22050, 1, "mygame")
s:write(samples)            -- a table of -32768..32767, or a string of s16le
s:volume(192)
```

**The user's volumes** (any program may set them, as any program may set
the master volume: they belong to whoever is at the machine):

| C | What |
|---|---|
| `audio_set_master(v)` | the master volume |
| `audio_set_app_volume(name, v)` | a name's app volume (256 forgets it) |
| `audio_reset_volumes()` | every app volume and the master back to 256 |
| `audio_list_apps(&list)` | every name playing or with a volume: its volume, open streams and peak; and the master |
| `audio_get_info(&info)` | the device, rate, streams, frames played, peak (and starts a new peak) and master |
| `audio_peek_info(&info)` | the same, without starting a new peak (the tray uses it) |

From Lua, `audio.master(v)` sets the master volume and `audio.info()`
returns the device information.

**Sound files.** `/lib/libaudiodec.so` (`src/user/lib/audiodec.h`)
decodes WAV (8, 16, 24 or 32-bit PCM, 32-bit float), MP3, FLAC (plain or
in Ogg) and Ogg Vorbis, told apart by their first bytes, from a file or
from memory, to interleaved 16-bit or float samples. `play` is built on
it:

```c
int err;
struct audiodec *d = audiodec_open("/usr/share/sounds/x.ogg", &err);
if (!d) { printf("%s\n", audiodec_strerror(err)); return 1; }
struct audiodec_info in;
audiodec_info(d, &in);                     /* format, rate, channels, bits, frames */
audio_open(&s, in.rate, in.channels <= 2 ? in.channels : 2, "mygame");
int16_t buf[4096 * AUDIODEC_MAX_CHANNELS];
uint64_t n;
while ((n = audiodec_read_s16(d, buf, 4096)) > 0)
    audio_write(&s, buf, (uint32_t)n);     /* (more than 2 channels: pick 2 first) */
audiodec_close(d);
```

`audiodec_open_memory(data, len, &err)` decodes bytes the program holds
(they must stay until `audiodec_close`); `audiodec_read_f32` gives floats;
`audiodec_seek` and `audiodec_tell` move by frames. `frames` in the info
is the length, or 0 for MP3 (known only after decoding it all). A program
links it with `APP_LIBS_<app> := $(AUDIODEC_LIBS)` in its `app.mk`.

A stream that arrives as it comes, such as internet radio, is decoded
with `audiodec_open_callbacks(read, ctx, &err)` (libaudiodec 1.1). The
callback `size_t read(void *ctx, void *buf, size_t len)` hands out as many
bytes as it has, and may wait for them; 0 means the end. The format is
told from the first bytes as for a file: MP3, Ogg Vorbis, FLAC or WAV
(FLAC in Ogg only from a file or memory). A stream has no length
(`frames` 0) and goes only forward: `audiodec_seek` refuses. The decoder
reads through the callback, so it belongs in the thread that waits for
the network, not in a program's event loop. `audiodectest` checks that
each format decodes the same from a callback giving 1, 7, 113 or 2000
bytes at a time as from memory.

Lua's `audio.radio` (audio 1.2, `docs/lua_api.md`) is built on it: a
thread downloads the station with libcurl and takes out the ICY song
titles, a second decodes through the callback, and the Lua loop takes
what is ready without waiting. The Jukebox's Radio tab plays stations
with it (`docs/jukebox.md`).

To keep a volume for the next session as well, native programs use
`src/user/lib/volumes.h`: `volumes_load`, `volumes_save`, `volumes_apply`,
and the read-change-write helpers `volumes_save_master` and
`volumes_save_app`.

**The protocol.** These map onto audiod requests (`src/include/rat/audio.h`):
`AUDIO_VOLUME` (a stream, or `AUDIO_MASTER` for the master),
`AUDIO_APP_VOLUME` (a name and a volume), `AUDIO_RESET`, `AUDIO_INFO`,
`AUDIO_PEEK`, `AUDIO_PROTECT` (root only) and `AUDIO_LIST`. `AUDIO_LIST`'s reply, `struct audio_list`,
is bigger than the ordinary reply: up to `AUDIO_LIST_MAX` (48) entries of
`struct audio_app` (name, volume, open streams, peak). Each entry's peak
counts from the previous `AUDIO_LIST`, so only one program should poll it
for meters; the mixer is that program.

## Files

| Path | What |
|---|---|
| `src/user/programs/audiod/audiod.c` | the mixer service: streams, app volumes, master |
| `src/user/programs/audiod/nodes.c` | the graph with the nodes of programs, the transport |
| `src/user/lib/audiograph.c`, `audiograph.h` | the graph itself: order, links, blocks |
| `src/user/lib/audiorule.c` | who may link what |
| `src/user/lib/audionode.c`, `audionode.h` | a program's side of a node |
| `src/user/lib/sound/lsound.c`, `lsound.h` | libsound |
| `src/user/lib/speaker.c`, `speaker.h` | the speaker protection |
| `src/user/apps/soundctl/soundctl.c` | the `soundctl` command |
| `src/user/apps/record/` | the `record` command; `wav.c`: WAV files (`make wav-check`) |
| `/etc/audio.conf` | the speaker protection's switch |
| `src/include/rat/audio.h` | the protocol |
| `src/user/lib/audio.c`, `audio.h` | the client library |
| `src/user/lib/volumes.c`, `volumes.h` | the saved volumes file |
| `src/user/programs/tray/tray.c` | the tray and its volume popup |
| `src/user/programs/volumemixerdlg/volumemixerdlg.c` | the volume mixer |
| `src/user/apps/lua/luaaudio.c` | the Lua `audio` module |
| `src/user/lib/audiodec.c`, `audiodec.h` | sound-file decoding (`libaudiodec.so`) |
| `src/user/apps/play/play.c` | the `play` command |
| `$LOCALAPPDATA/volumemixer` | each user's volumes |
