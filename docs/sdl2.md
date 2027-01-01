# SDL 2 on LeptOS

LeptOS has [SDL 2](https://libsdl.org) (Simple DirectMedia Layer), the
library most games and media programs are written on. It is
`/lib/libSDL2.so`, SDL 2.32.10. A program written for SDL 2 on Linux or
Windows builds here unchanged. It draws with SDL's surfaces, its software
renderer or OpenGL 1.1 (LeptOS's own, in software: `docs/opengl.md`),
plays sound through SDL's audio callback, and uses SDL's threads, timers
and events.

`sdldemo.lapp` (the **SDL Demo** icon on every desktop) is a small example.
Balls bounce around a resizable window, drawn with an `SDL_Renderer`, and
each bounce beeps through the audio callback. Click to add a ball. Space
adds one and Backspace removes one, M turns the sound off, F or F11 goes
fullscreen, and Esc quits. With a game controller, a white ball follows the left
stick, A adds a ball (with a short rumble), B takes one away and Back
quits; a panel in the corner shows the sticks, the triggers and the
buttons held. Two more programs on SDL ship with LeptOS:
`gears.lapp`, the OpenGL demo, and the Video Player, which is FFmpeg's
`ffplay` (`docs/video.md`).

## What works

| Part of SDL | On LeptOS |
|---|---|
| Video | a window is a LeptOS window (libgfx); its surface is the window's own pixels (`SDL_PIXELFORMAT_RGB888`) |
| Rendering | the software renderer (`SDL_CreateRenderer` gives it): textures, scaling, blending, colour and alpha mods, lines, rectangles, geometry |
| OpenGL | `SDL_WINDOW_OPENGL` and `SDL_GL_*`: OpenGL 1.1 compatibility contexts from `libGL.so.1`, which SDL loads when first asked; depth and stencil buffers; `SDL_GL_SetSwapInterval` paces to 60/n a second (`docs/opengl.md`) |
| Keyboard | key events with SDL scancodes (PC keys, the E0 keys) and the key codes of the user's layout (`SDLK_z` is the key that writes z); text input (`SDL_TEXTINPUT`) in the user's keyboard layout, accented letters included |
| Mouse | motion, left, right and middle buttons, the wheel (`SDL_MOUSEWHEEL`); relative mode (`SDL_SetRelativeMouseMode`: the display holds the pointer, hidden, and sends every movement as `xrel`, `yrel`, for mouse look; a Super key or Alt-Tab lets go, a click in the window takes it back); `SDL_ShowCursor`; `SDL_WarpMouseInWindow` |
| Game controllers | `inputd`'s pads (`docs/gamepads.md`) as joysticks; the standard ones (Xbox, PlayStation, mapped) are game controllers with no mapping to add; pads coming and going (`SDL_CONTROLLERDEVICEADDED`/`REMOVED`); `SDL_GameControllerRumble` / `SDL_JoystickRumble` |
| Window events | close, focus, moved, resized (maximise and restore by the user, Super+Up) |
| Fullscreen | `SDL_WINDOW_FULLSCREEN` / `_DESKTOP`: a borderless window over the desktop area (the screen below the top strip) |
| Audio | output: one audiod stream per device, any rate, mono or stereo, any sample format (SDL converts); listed in the volume mixer by the program's name |
| Recording | the microphone, what is heard, and the sound of any other program's node, such as a software sound card (`SDL_GetNumAudioDevices(1)`; NULL opens the microphone); any rate and sample format, mono or stereo (SDL converts); only for users in the group `audio` |
| Threads | `SDL_CreateThread`, mutexes, semaphores, condition variables, TLS, atomics: on LeptOS's pthreads (`docs/threads.md`) |
| Timers | `SDL_GetTicks`, `SDL_Delay`, `SDL_AddTimer` (a timer thread), the performance counter |
| Clipboard | text, through clipd (up to 4096 bytes; `clipboard.md`) |
| Message boxes | `SDL_ShowSimpleMessageBox` and `SDL_ShowMessageBox` with one button, or two (OK/Cancel), through msgbox |
| Files | `SDL_RWops`; `SDL_GetBasePath` (the program's folder, however it was started); `SDL_GetPrefPath` (`$LOCALAPPDATA/<org>/<app>/`, else `~/.config/<org>/<app>/`, made if missing) |
| Locale | `SDL_GetPreferredLocales` from `LANG`, which login sets |
| Shared objects | `SDL_LoadObject` / `SDL_LoadFunction` (dlopen) |

Not there:
- OpenGL 3.0 and later, core and ES profiles (`SDL_GL_CreateContext` fails with "OpenGL 1.1 only"), and Vulkan: LeptOS has no 3D driver, and its GL is 1.1 in software.
- Haptics (the `SDL_Haptic` force-feedback API; rumble itself works), sensors, a pad's lights, and battery information.
- Custom cursors: a cursor can be made and set, but the pointer keeps its
  own shape (shown or hidden, `SDL_ShowCursor`).
- `SDL_OpenURL`.

The window protocol also lacks a few requests. Moving a window from the program is ignored. Resizing it from the
program (`SDL_SetWindowSize`) and toggling fullscreen work by opening the
window again, so the window takes a new place on screen. `SDL_HideWindow` closes it, with
the picture kept for the next `SDL_ShowWindow`. A window larger than the
screen gets the largest size there is, also one of a fixed size: read its
size back (`SDL_GetWindowSize`). The user can still
maximise a resizable window, and the program gets `SDL_WINDOWEVENT_RESIZED`.

## Building a program

In the source tree, a POSIX app in `src/user/apps/<app>/` gets SDL through
its `app.mk` (see `apps/sdldemo/app.mk`):

```make
APP_LIBS_<app> := $(SDL_LIB)
$(BUILD_DIR)/app/apps/<app>/%.o: APP_CFLAGS += $(SDL_CFLAGS)
$(BUILD_DIR)/app/apps/<app>/<app>.o: $(SDL_STAMP)
```

With the devkit, `leptos-cc` already searches SDL's headers and links
`libSDL2.so` when the program uses it:

```sh
leptos-cc -O2 -o game game.c -lSDL2
```

Both `#include "SDL.h"` (as `sdl2-config --cflags` gives on Linux) and
`#include <SDL2/SDL.h>` work. `-lSDL2main` is accepted and ignored, since
SDL needs no `main` of its own here.

A minimal program:

```c
#include "SDL.h"

int main(int argc, char **argv)
{
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window *w = SDL_CreateWindow("Hello", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                     320, 200, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *r = SDL_CreateRenderer(w, -1, 0);
    for (;;) {
        SDL_Event e;
        if (SDL_WaitEvent(&e) && e.type == SDL_QUIT)
            break;
        SDL_SetRenderDrawColor(r, 0x30, 0x60, 0xC0, 0xFF);
        SDL_RenderClear(r);
        SDL_RenderPresent(r);
    }
    SDL_Quit();
    return 0;
}
```

## How it is made

SDL's own sources are in `third_party/SDL2`, unmodified. Only the parts
LeptOS builds are kept: the core, the pthread, Unix timer and Unix locale
backends, dlopen, the software renderer, and the dummy haptic, sensor and
misc backends. `third_party/README.md` gives the release and
its checksum. LeptOS's own parts are in `src/user/lib/sdl2/`:

| File | What |
|---|---|
| `SDL_config.h` | the build's configuration, written by hand instead of by CMake: which C library functions there are, which backends |
| `SDL_leptosvideo.c` | the video driver: windows, the framebuffer, events, clipboard, message boxes, OpenGL contexts |
| `SDL_leptosaudio.c` | the audio driver: an audiod stream |
| `SDL_leptosfilesystem.c` | `SDL_GetBasePath`, `SDL_GetPrefPath` |
| `SDL_leptosjoystick.c` | joysticks and game controllers: `inputd`'s pads, read at each update (`PAD_STATE`), the list twice a second; in SDL's dummy joystick slot, whose own driver is not built |

SDL picks its drivers from fixed lists in its own sources. Every platform
may have the "dummy" video and audio drivers, so LeptOS's drivers fill
those places (`DUMMY_bootstrap`, `DUMMYAUDIO_bootstrap`) under the name
`leptos`. SDL's own dummy drivers are not built.

SDL is compiled as a plain Unix. `src/user/mk/sdl2.mk` takes away the
compiler's Linux macros, so no Linux-only path (evdev, udev, ALSA, D-Bus)
is chosen. SDL's headers include `"SDL_config.h"`, so the build copies
them, with ours, into one folder (`include/SDL2`). SDL and its programs
compile against that copy, and the devkit ships it as
`include/SDL2`. The library is `libSDL2.so.0` (file `libSDL2.so.0.3200.10`,
the version Linux gives SDL 2.32.10; Linux names it `libSDL2-2.0.so.0`).
It needs `libgfx.so` and `libc.so`.

**Windows.** SDL sets a new window's title only after its driver made the
window. So the libgfx window opens when SDL first shows the window; a
hidden one that is drawn into has pixels of its own until then. The window's
surface is the libgfx window's pixel buffer, which the display server
shares. `SDL_UpdateWindowSurface` and `SDL_RenderPresent` mark the changed
rectangles (`gfx_damage`) and show them (`gfx_show`).

**Events.** A program's messages all arrive in its one mailbox. For every
message, `SDL_PollEvent` asks each window in turn whether it is that
window's (`gfx_handle_message`, libgfx 2.2), and turns the window's events
into SDL's:
- the PC scancode into SDL's scancode;
- the typed character, from the user's layout, into `SDL_TEXTINPUT`;
- button changes into button events.

To take only the messages already waiting, without stopping, the driver
uses `sys_receive_poll`: a receive with the timeout `RAT_RECEIVE_POLL`,
which returns at once. `SDL_WaitEvent` waits in `sys_receive` instead. When
another thread pushes an event, SDL wakes the waiting thread: the driver
sends the process a message of its own, which is then dropped. Messages
that are not the display's are dropped too, because an SDL program
receives through SDL.

**Audio.** SDL's audio thread calls the program's callback into the
driver's buffer, then the driver writes it to the stream (`audio_write`).
The write waits while audiod's ring is full, and that waiting paces the
thread. The stream's name, which the volume mixer shows, is
`SDL_HINT_AUDIO_DEVICE_APP_NAME` if set, otherwise the program's name
(`program_invocation_short_name`, which libc sets from `argv[0]`).

**Recording.** A device opened for recording is a node in audiod's graph
(libsound, `docs/sound.md`), named as the stream is. SDL's list has:

| Device | What |
|---|---|
| `Microphone` | the card's microphone, if it has one |
| `What is heard` | all that goes to the card, before the volume |
| any other name | the node of a program that gives sound out, its first two outputs |

The list is made when SDL's audio starts, so a node that comes later is not
in it. The microphone and the card are looked up again every second, so
recording goes on when a USB headset is plugged in or out. If the new card
has another rate, the driver converts to the rate the device began with.

The node is linked to what it hears only while the device is not paused.
Until then the microphone's hardware is off, and the tray names nobody who
listens. libsound's thread puts each block into a ring of 0.7 seconds, from
where SDL's thread takes it; blocks that came too late are silence, so the
rest keeps its time. `libsound.so` is loaded when SDL's audio starts.

**SDL's dynamic API** stays on, because SDL refuses to build without it.
Setting `SDL_DYNAMIC_API=/path/to/libSDL2.so` makes a program use that SDL
instead of `/lib`'s.

## Tests

`sdltest` is one of the boot tests (`tests.list`). Its checks cover:
- the drivers chosen, and a display mode;
- a window's fills read back from its pixels;
- a window larger than the screen, resizable or not, made to fit;
- a hidden window drawn into, shown, hidden and shown again;
- a fullscreen window after the screen became smaller;
- the key codes of a Hungarian layout;
- the software renderer with a scaled streaming texture, read back;
- OpenGL: a GL 1.1 context in an `SDL_WINDOW_OPENGL` window, GL reached
  through `SDL_GL_GetProcAddress`, a triangle drawn and read back, the
  buffers following a new window size, the attributes, the swap interval,
  and GL 3 refused;
- timers firing and stopping, and `SDL_Delay`;
- a thread and a semaphore, and two threads under an SDL mutex;
- an audio device in float at 22050 Hz, pulled by SDL's audio thread;
- recording: a node of the test's own, sample by sample, and converted to 16
  bits, mono and 22050 Hz; not linked while paused; a node that has gone
  refused; the microphone, if there is one;
- a pushed event polled back;
- another thread's event waking `SDL_WaitEvent`;
- the base path, and a pref path made.

## Files

| File | What |
|---|---|
| `third_party/SDL2/` | SDL 2.32.10, unmodified |
| `src/user/lib/sdl2/` | LeptOS's configuration and drivers |
| `src/user/mk/sdl2.mk` | the build: staged headers, `libSDL2.a` |
| `src/user/mk/sharedlibs.mk`, `mk/libversions.mk` | `libSDL2.so` and its soname |
| `src/user/apps/sdltest/` | the boot test |
| `src/user/apps/sdldemo/`, `src/packs/sdldemo/` | the demo and its pack |
