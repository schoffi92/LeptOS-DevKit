# OpenAL Soft for LeptOS

OpenAL Soft 1.24.3, the 3D audio library games use for positional sound
(OpenAL 1.1 with EFX effects, HRTF and the usual extensions), built with
the devkit's toolchain file as a static library, with a backend of its
own for LeptOS's playback service, audiod.

```sh
./build.sh            # fetch, patch, build: dist/ and openal.lapp
./build.sh install    # and put it in the devkit: include/AL/, lib/libopenal.a,
                      # lib/pkgconfig/openal.pc
./build.sh clean
```

A program links it like this:

```sh
leptos-c++ -o game game.cpp -lopenal -lgfx      # C++: libc++ comes along
leptos-cc  -o game game.c   $(PKG_CONFIG_LIBDIR=<devkit>/lib/pkgconfig pkg-config --libs openal)
```

`libopenal.a` is C++ inside, so a C program also links libc++
(`-lc++ -lc++abi -lunwind`, which `openal.pc` lists), and sound goes
through libgfx (`-lgfx`). In CMake, `find_package(OpenAL)` finds the
header and the library in the devkit. Add `gfx` and, for C, the libc++
libraries to the target's link libraries.

`openal.lapp` holds three programs for trying it on LeptOS:
- `openal-info` lists the devices and what they can do;
- `altonegen -w sine -f 440` plays tones (OpenAL Soft's example);
- `altest` plays a tone on the left, then one on the right.

Run them from a shell as `/apps/openal/bin/<tool>`.

## The LeptOS backend

`files/alc/backends/leptos.cpp` plays through audiod with libgfx's
`<audio.h>` (`docs/gfx_api.md`): one stream of 16-bit samples, mono or
stereo, at any rate from 4 to 96 kHz (audiod resamples to the card's
rate). The stream is named after the program, which is how the volume
mixer lists it. A mixer thread renders `mUpdateSize` frames at a time
and keeps about `mBufferSize` frames in audiod's ring, which sets the
latency. `alsoft.conf`'s `period_size` and `periods` change both, as on
other systems. The device is called "LeptOS Audio". Without audiod no
device opens (`alcOpenDevice` gives `NULL`).

The backend is the first in the list, so it's the default. The others
that are built are `wave` (to a file: `drivers = wave` in `alsoft.conf`)
and `null`.

## How it differs

| OpenAL Soft wants | On LeptOS |
|---|---|
| a sound system it knows (PipeWire, PulseAudio, ALSA, OSS...) | the patch: the `leptos` backend, on by default where the toolchain file sets `LEPTOS` (`ALSOFT_BACKEND_LEPTOS`) |
| C11 threads when `<threads.h>` exists | the patch: pthreads. LeptOS has none of the C11 thread functions, and older devkits came with newlib's `<threads.h>` all the same |
| `libatomic`, if a test links with it | the patch: not tested. LeptOS has no `libatomic`, and `leptos-c++` drops `-latomic`, so the C++ test passed and every C test after it failed |
| `__cxa_thread_atexit` (for `thread_local` objects with destructors) | `ports/libcxx`: libc++abi now builds its own for LeptOS (it did so only for `UNIX`). Rebuild libc++ first (`ports/libcxx/build.sh`) |
| CMake 3.26 or later | `build.sh` fetches CMake 3.31.8 when the one on the machine is older |
| capture (`alcCaptureOpenDevice`) | not there: audiod only plays |

## Tests

On LeptOS 2027.1 itself the pack was installed and `openal-info` ran; no
sound was played there.
`test/run_host_tests.sh` builds the same sources and backend for Linux or
WSL, over `test/audiod_standin.c`. That file is libgfx's audio calls on
the same ring as audiod's (`<rat/audio.h>`), drained at the stream's rate
in 10 ms steps, as a sound card takes it.

`test/altest.c` checks the device's name and rate, then plays a 440 Hz
tone on the left and an 880 Hz one on the right. `test/check_output.py`
checks what the stand-in took:
- 44.1 kHz stereo, with the stream named after the program;
- each tone's pitch and side;
- about two seconds of sound, with no gaps and no underruns.

This runs with audiod's ring at 8192 frames and at 1024, and once more
with no audiod (no device must open). All checks pass.
