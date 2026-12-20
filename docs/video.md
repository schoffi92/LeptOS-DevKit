# Video and audio files: FFmpeg on LeptOS

LeptOS has [FFmpeg](https://ffmpeg.org) 9.1: its libraries in `/lib`, the
`ffmpeg` and `ffprobe` tools in `/bin`, and its player `ffplay` as the
**Video Player** app. AV1 is decoded by [dav1d](https://code.videolan.org/videolan/dav1d)
1.5.5, VideoLAN's decoder, which FFmpeg uses through `libdav1d.so`. FFmpeg
and dav1d are vendored unmodified (`third_party/ffmpeg`,
`third_party/dav1d`), built with the x86-64 assembly they come with, and
licensed LGPL 2.1 or later (FFmpeg, built without its GPL parts) and BSD
(dav1d).

## The Video Player

Double-click a video in Files, or open **Video Player** on the desktop and
pick one. The player opens a window the size of the video (smaller if the
screen is smaller), plays the sound through audiod (the volume mixer lists
it as `ffplay`), and closes at the end. `open film.mkv` in the terminal does
the same.

The keys are ffplay's own:

| Key | What |
|---|---|
| q, Esc | quit |
| f, double-click | full screen |
| p, Space | pause |
| m | mute |
| 9 and 0, / and * | volume down and up |
| Left, Right | back and forward 10 seconds |
| Down, Up | back and forward a minute |
| Page Down, Page Up | the previous or next chapter (10 minutes if there are none) |
| right click | go to that fraction of the film (the window's width is all of it) |
| s | step a frame at a time |
| a, v, t | the next audio, video or subtitle stream |
| w | cycle the display: video, audio waveform, spectrum |

The pack is `ffplay.lapp` (`src/packs/ffplay`). Its entry is `videoplay`,
a small wrapper (`src/user/apps/videoplay`):

1. Without a file it shows the file dialog.
2. It opens the file with libavformat and finds a decoder for its streams.
   If either fails it shows an error box: ffplay itself would only print
   to a terminal the user does not see, and exit 0.
3. It runs `ffplay -i <file>` (`ffplay.c` unmodified, on SDL 2:
   `docs/sdl2.md`) with `posix_spawn` and waits for it.

The pack registers the video file types (`.mkv .webm .mp4 .m4v .mov .avi
.mpg .mpeg .ts .ogv .flv .wmv .3gp`), so Files and `open` send them to it
(`docs/file_types.md`).

## ffmpeg and ffprobe

The tools are FFmpeg's own, with their usual options:

```sh
ffprobe -hide_banner film.mkv                           # what is in a file
ffmpeg -i song.wav song.flac                            # convert
ffmpeg -i clip.mp4 -vf hflip -c:v ffv1 mirrored.mkv     # filter, re-encode
ffmpeg -i film.mkv -map 0:a -c copy sound.mka           # take out the sound
ffmpeg -i film.mkv -f framemd5 -                        # a checksum per frame
```

Starting takes a moment (about 1.7 s in a VM), because `ld.so` reads the
libraries, 11 MB of them, from the disk.

## What it decodes

The components are chosen in `tools/build-ffmpeg.sh` (`DECODERS`,
`DEMUXERS`, ...):

| Kind | Which |
|---|---|
| Video | H.264, HEVC (H.265), AV1 (dav1d), VP8, VP9, MPEG-4 Part 2 (DivX, Xvid), MS MPEG-4 v1-v3 (DivX 3), MPEG-1, MPEG-2, H.263, FLV1, WMV1-3, VC-1, Theora, MJPEG, PNG, FFV1, raw |
| Audio | AAC, MP3, MP2, AC-3, E-AC-3, DTS, Opus, Vorbis, FLAC, ALAC, WMA v1-v2, PCM (8 to 64 bits, A-law, mu-law) |
| Subtitles | SubRip, ASS/SSA, DVD, Blu-ray (PGS), DVB |
| Containers | Matroska and WebM, MP4/MOV/3GP, AVI, MPEG-TS, MPEG-PS, FLV, ASF (WMV), Ogg, WAV, FLAC, MP3, AAC (ADTS), AC-3, DTS, IVF, OBU, raw streams, image sequences |
| Encoders | FLAC, AAC, MPEG-4, FFV1, MJPEG, PNG, PCM, raw |
| Writing | Matroska, WebM, MP4, MOV, AVI, Ogg, WAV, FLAC, ADTS, NUT, images; framemd5, framecrc, md5, crc, null (for checking) |
| Filters | scale, aresample, format, trim, setpts, fps, crop, pad, hflip, vflip, transpose, split, volume, apad, null sources and sinks, and what conversion needs |
| Protocols | file, pipe, tcp, http |

There are no GPL encoders (x264, x265). Encoding is for converting and
for the tests.

### Adding a codec

1. Add its name to the list in `tools/build-ffmpeg.sh` (`DECODERS`, and its
   parser or demuxer if it has one). `third_party/ffmpeg/configure
   --list-decoders` gives the names. FFmpeg's `configure` turns on what the
   component needs: a decoder's DSP code, a demuxer's helper code.
2. Build. The script reruns `configure` when its arguments change (it keeps
   them in `configure.args` in the build directory), so a list change
   rebuilds what depends on it.
3. If it needs an outside library, that library has to be built for LeptOS
   first, with a `.pc` file in the pkg-config folder, as dav1d's is (below).

## The libraries

FFmpeg builds its shared libraries itself (`--enable-shared`): its Makefile
knows which objects go into each one, and links them as upstream does
(`-Bsymbolic`, a version script exporting only the public names). The
sonames follow FFmpeg's own major versions:

| Library | Soname | Holds | Needs |
|---|---|---|---|
| `libavutil.so` | `.61` | common code: frames, pixel formats, maths, logging, options | `libc.so` |
| `libswresample.so` | `.7` | audio sample format, rate and channel conversion | `libavutil.so` |
| `libswscale.so` | `.10` | picture scaling and pixel format conversion | `libavutil.so` |
| `libavcodec.so` | `.63` | the decoders and encoders, parsers, bitstream filters | `libswresample.so`, `libdav1d.so`, `libz.so` |
| `libavformat.so` | `.63` | containers (demuxers and muxers), protocols | `libavcodec.so` |
| `libavfilter.so` | `.12` | the filters | `libswscale.so`, `libswresample.so` |
| `libavdevice.so` | `.63` | input and output devices (none are built; ffmpeg needs it) | `libavformat.so` |
| `libdav1d.so` | `.7` | AV1 decoding | `libc.so` |

A program using them includes FFmpeg's headers as usual (`#include
<libavformat/avformat.h>`), from `/usr/include` on LeptOS or the devkit's
`include`, and links `-lavformat -lavcodec -lavutil`. `<dav1d/dav1d.h>` is
there too, for using dav1d directly.

## How it is built

**FFmpeg.** `src/user/mk/ffmpeg.mk` runs `tools/build-ffmpeg.sh`, which
runs FFmpeg's own `configure` and `make`, as `tools/build-newlib.sh` does
for newlib. Its lists of components and its generated headers are too many
to keep by hand. It is a cross build:
- `configure` compiles its test programs with LeptOS's flags and links them
  with a wrapper (`leptos-ld`, written by the script) as LeptOS programs
  against `libc.so`, so what it finds is what LeptOS has;
- `--target-os=none` and newlib's `__linux__` choose the Linux code paths
  that the POSIX layer supports;
- NASM 3.02 (`third_party/nasm`, built for the build machine by
  `src/user/mk/nasm.mk`) assembles the x86 code. Ubuntu's NASM is too old
  for swscale's.

The build also leaves FFmpeg's public headers in `staged/usr/include` (its
`make install-headers`), which `mk/drive.mk` copies to `/usr/include` and
the devkit.

**pkg-config.** FFmpeg finds dav1d and SDL 2 through pkg-config. The build
writes `dav1d.pc` and `sdl2.pc` into `pkgconfig/` in the build directory,
and `PKG_CONFIG_LIBDIR` points only there, so none of the build machine's
`.pc` files (which describe Linux libraries) are found. `sdl2.pc` lists
`-lgfx` too, so the linker can resolve `libSDL2.so`'s own needs.

**dav1d** needs meson 0.54, newer than the build machine's 0.53, so
`src/user/mk/dav1d.mk` compiles it with make. `src/user/lib/dav1d` holds
what meson would generate (`config.h`, `config.asm`, `vcs_version.h`),
written by hand for x86-64. Its 8-bit and 16-bit (high bit depth) code is
built twice from the same sources, as meson does.

**Maths.** FFmpeg's audio decoders (Opus especially) depend on `exp2f`,
`powf`, `sinf` and the like being as exact as glibc's. newlib is built with
`-D__OBSOLETE_MATH=0` (`tools/build-newlib.sh`), which selects its newer
functions (ARM's optimized routines, the ones glibc also uses). With the
older ones, a few Opus samples came out one bit different from the build
machine's.

**The drive** holds the libraries and the tools, about 14 MB of them
(`DRIVE_SIZE` in `mk/drive.mk`; the packs, the Video Player among them,
are boot modules of their own).

## Tests

`make media-samples` makes a set of test clips on the build machine:

1. It builds the same FFmpeg 9.1, with the same components, for Linux
   (`build-ffmpeg.sh` with `FF_HOST=1`).
2. The build machine's own ffmpeg (`sudo apt install ffmpeg`, which has the
   encoders) encodes 19 short clips (`tools/make-media.sh`): H.264, HEVC,
   AV1, VP9, VP8, MPEG-4, DivX 3, WMV2, MPEG-2, FLV1, Theora and MJPEG video,
   with AAC, AC-3, E-AC-3, Opus, Vorbis, MP3, MP2, WMA, PCM and ALAC audio,
   plus a 720p H.264 and a 1080p HEVC clip, 6.6 MB in all.
3. The Linux build writes each clip's decoded frames as a `framemd5`
   reference.

The clips are not in the repository, and a build does not need them. When
they exist, the tests pack carries them in `share/media` (`/apps/tests/share/media`). `fftest` runs
at boot (`/kernel/launch.list`) and checks:
- `ffprobe` on a WAV;
- FLAC and FFV1 round trips (exact) and AAC and MPEG-4 encodes (close);
- a filter, and `-benchmark`;
- every clip decoded on LeptOS, with the same `framemd5` as on the build
  machine;
- the Video Player: a tone without a window, a clip in one, the 720p and
  1080p clips (frames dropped, A-V drift), and `open` sending a `.mkv` to
  it.

In a VirtualBox VM the 720p clip plays without dropping a frame, and the
1080p HEVC clip drops one or two of 125.

## Limits

- One CPU and no hardware decoding: 1080p is about the most that plays
  smoothly, and heavy AV1 or 10-bit HEVC at 1080p may drop frames.
- No HTTPS (FFmpeg is built without TLS). `http://` works, and `curl` or
  `wget` can fetch the file first.
- Text subtitles (SubRip, ASS) are decoded, but ffplay draws only picture
  subtitles (DVD, PGS, DVB). Drawing text would need libass.
- The mouse wheel does nothing: ffplay itself does not use it. Seek with
  the arrow keys, or click the right button across the window.

## Files

| File | What |
|---|---|
| `third_party/ffmpeg/`, `third_party/dav1d/`, `third_party/nasm/` | the sources, unmodified |
| `tools/build-ffmpeg.sh` | FFmpeg's configure and make; the component lists |
| `src/user/mk/ffmpeg.mk`, `dav1d.mk`, `nasm.mk` | the build |
| `src/user/lib/dav1d/` | dav1d's generated configuration, by hand |
| `src/user/mk/sharedlibs.mk`, `mk/libversions.mk` | the `.so` files and their sonames |
| `mk/media.mk`, `tools/make-media.sh` | `make media-samples` |
| `src/user/apps/fftest/` | the boot test |
| `src/user/apps/videoplay/`, `src/packs/ffplay/` | the Video Player |
