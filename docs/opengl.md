# OpenGL on LeptOS

LeptOS has OpenGL 1.1, drawn in software: `/lib/libGL.so.1` and
`/lib/libGLU.so.1`. Both are our own code (`src/user/lib/gl`,
`src/user/lib/glu`); only the headers come from Mesa. There is no 3D
hardware behind them. The library draws into a framebuffer in memory, and
the picture is copied into an ordinary window. Programs written for GL 1.1
on Linux or Windows (fixed-function: `glBegin`/`glEnd`, vertex arrays,
lights, textures, display lists) build and run unchanged. The common way in
is through SDL 2 (`SDL_WINDOW_OPENGL`, `docs/sdl2.md`); `<GL/lept.h>` is the
way in without SDL.

`gears.lapp` (the **Gears** icon on every desktop) is the demo: three
meshing gears, each a display list, lit by one light. Arrows turn the view,
+ and - zoom, Space pauses, P steps through post-processing presets (below,
"Post-processing"), and Esc or q quits. Dragging with the mouse
turns the view too. The frame rate is drawn in the corner with `glBitmap`.

```
glGetString(GL_VENDOR)     "LeptOS"
glGetString(GL_RENDERER)   "LeptOS software rasterizer"
glGetString(GL_VERSION)    "1.1 LeptOS"
glGetString(GL_EXTENSIONS) "GL_ARB_multitexture GL_EXT_texture_env_combine
                            GL_EXT_texture_env_add GL_ARB_point_parameters
                            GL_EXT_point_parameters GL_EXT_compiled_vertex_array
                            GL_SGIS_generate_mipmap GL_SGIS_texture_edge_clamp
                            GL_EXT_texture_edge_clamp GL_EXT_bgra"
```

## What is there

Every function of OpenGL 1.1 is there:

| Part | On LeptOS |
|---|---|
| Geometry | `glBegin`/`glEnd` with every primitive; vertex, normal, colour, texture coordinate and edge-flag arrays (`glDrawArrays`, `glDrawElements`, `glArrayElement`, `glInterleavedArrays`) |
| Transformation | the modelview (32 deep), projection (4) and texture (4) stacks; `glViewport`, `glDepthRange`; six user clip planes |
| Clipping | against the view volume in clip coordinates, so a polygon reaching behind the eye is cut at the near plane |
| Rasterization | GL's rules: a pixel is drawn when its centre is inside, so two triangles sharing an edge never leave a gap or draw a pixel twice; colours, depth and texture coordinates interpolated with perspective correction; points up to 64 pixels, lines up to 16, line and polygon stipple, polygon modes, culling, `glPolygonOffset` |
| Lighting | eight lights (directional, point, spot, attenuation), materials, `glColorMaterial`, two-sided lighting, the local viewer; smooth and flat shading |
| Textures | 1D and 2D texture objects up to 2048x2048, every internal format of 1.1, mipmaps, every filter, repeat and clamp, borders, the four environment modes, `glTexSubImage`, `glCopyTexImage`, texture coordinate generation (object, eye, sphere map) |
| Multitexture | `GL_ARB_multitexture`: four texture units, each with its own textures, environment, coordinates and texture matrix; `GL_EXT_texture_env_combine`: a unit's environment chosen from sources, operands and functions (below, "Multitexture") |
| What games ask for | `GL_EXT_texture_env_add` (`GL_ADD`, as an environment of its own and inside `GL_COMBINE_EXT`); `GL_ARB_point_parameters` and `GL_EXT_point_parameters` (`glPointParameterf(v)` under the ARB, EXT and GL 1.4 names: a point's size by its distance, within a minimum and maximum; the fade threshold is kept but needs multisampling, which there is none of); `GL_EXT_compiled_vertex_array` (`glLockArraysEXT`, `glUnlockArraysEXT`: accepted, nothing kept); `GL_SGIS_generate_mipmap` (`GL_GENERATE_MIPMAP_SGIS`: changing level 0 remakes the others, 2x2 averages); `GL_CLAMP_TO_EDGE` (`GL_SGIS_texture_edge_clamp`); `GL_BGRA` (`GL_EXT_bgra`). See `docs/porting-games.md` |
| Fragments | fog (linear, exp, exp2), scissor, alpha test, stencil (8 bits), depth test, blending, logic ops, colour, depth and stencil masks |
| Pixels | `glDrawPixels`, `glReadPixels`, `glCopyPixels`, `glBitmap`, `glRasterPos`, every format and type of 1.1, `glPixelStore`, `glPixelTransfer`, `glPixelMap`, `glPixelZoom` |
| Display lists | everything GL lets a list hold; images are copied with the unpack state of the moment, arrays are read when the list is made; lists can call lists (64 deep) |
| State | `glPushAttrib`/`glPopAttrib` (16 deep), `glPushClientAttrib`, every `glGet*` |
| Other | selection and feedback (`glRenderMode`, the name stack), evaluators (`glMap1`, `glMap2`, `glEvalMesh`), `glHint` |

GLU (`<GL/glu.h>`) has:
- the matrices: `gluPerspective`, `gluLookAt`, `gluOrtho2D`, `gluPickMatrix`, `gluProject` and `gluUnProject`;
- scaling and mipmaps: `gluScaleImage`, `gluBuild1DMipmaps` and `gluBuild2DMipmaps`;
- quadrics: spheres, cylinders, disks and partial disks, with normals and texture coordinates;
- `gluErrorString` and `gluGetString`.

Not there:
- The accumulation buffer. `glAccum` gives `GL_INVALID_OPERATION`, as GL
  allows when a framebuffer has no accumulation bits.
- Colour-index mode. Every context is RGBA, and `glIndex*` and
  `glIndexMask` are accepted and do nothing.
- Antialiasing. `GL_POINT_SMOOTH`, `GL_LINE_SMOOTH` and `GL_POLYGON_SMOOTH`
  can be enabled and change nothing, since GL makes them hints. (The `fxaa`
  post-processing effect smooths the finished picture's edges instead:
  "Post-processing".)
- Other extensions, and anything else after 1.1 (3D textures, shaders,
  buffer objects). SDL refuses a context of version 3.0 or later, or a core
  or ES profile.
- GLU's tessellator, NURBS and 3D mipmaps.

## Contexts: `<GL/lept.h>`

`<GL/lept.h>` plays the part of GLX, WGL or EGL. A context owns its
buffers: colour (RGBA, 8 bits each), and depth (float) and stencil
(8 bits) if asked for. GL draws into them, and `lglSwapWindow` copies the
picture into a gfx window (`docs/gfx_api.md`). The window is the front
buffer, and the context's colour buffer is the back buffer.

```c
#include <gfx.h>
#include <GL/gl.h>
#include <GL/lept.h>

int main(void)
{
    struct gfx_window w;
    if (gfx_open(&w, 400, 300, "Triangle") < 0)
        return 1;
    LGLcontext *ctx = lglCreateContext(w.width, w.height, LGL_DEPTH);
    lglMakeCurrent(ctx);
    for (;;) {
        glClearColor(0.1f, 0.1f, 0.2f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glBegin(GL_TRIANGLES);
        glColor3f(1, 0, 0); glVertex2f(-0.8f, -0.8f);
        glColor3f(0, 1, 0); glVertex2f( 0.8f, -0.8f);
        glColor3f(0, 0, 1); glVertex2f( 0.0f,  0.8f);
        glEnd();
        lglSwapWindow(ctx, &w);
        struct gfx_event e;
        gfx_wait(&w, &e);
        if (e.type == WIN_EVENT_CLOSE)
            break;
    }
    lglDestroyContext(ctx);
    gfx_close(&w);
    return 0;
}
```

| Function | What |
|---|---|
| `lglCreateContext(w, h, flags)` | a context with buffers of w x h; `LGL_DEPTH`, `LGL_STENCIL` |
| `lglMakeCurrent(ctx)` | the calling thread's current context (NULL: none). The first time, the viewport and scissor box become the whole buffer, as with GLX |
| `lglResizeBuffers(ctx, w, h)` | new buffer sizes after the window was resized; the contents become undefined, and the viewport is the program's to set |
| `lglSwapWindow(ctx, &w)` | copy the picture into the window and show it |
| `lglCopyToXRGB(ctx, dst, stride, w, h)` | the picture as 0x00RRGGBB pixels, top row first (for tests, or a program's own window code) |
| `lglGetProcAddress("glDrawArrays")` | a GL function's address by name |
| `lglSetPost(ctx, chain)`, `lglGetPost(ctx)` | post-processing (below) |
| `lglSetPostDepth(ctx, near, far)`, `lglSetPostCallback(ctx, fn, user)` | the depth effects' planes; the program's own effect |
| `lglPostEffects(&count)` | every effect a chain may name, in the order they run: name, range, default, whether it needs depth |
| `lglPostPresets(&count)` | ready-made chains with names (off, retro CRT, soft glow, depth of field, fog, film, 8-bit): gears' P key, the Games app |

Each thread has its own current context (a thread-local in `libGL.so`). A
context's GL calls must come from the thread where it is current.

## With SDL

SDL 2's LeptOS driver opens `libGL.so.1` (with `dlopen`) when a program
first asks for GL, as SDL does on Linux: `libSDL2.so` itself does not need
libGL, so programs that never use GL do not load it. (A program calling GL
functions has libGL loaded already, and the `dlopen` finds that copy.) An
SDL GL context is an `LGLcontext`.

- `SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, ...)` and `SDL_GL_STENCIL_SIZE`
  choose the buffers. SDL asks for 2.1 by default, and a 1.1 context is
  given, as GLX gives such programs whatever it has.
- `SDL_GL_SwapWindow` copies the picture into the window.
- A window's buffers follow its size. They are resized before the program
  hears `SDL_WINDOWEVENT_RESIZED`, so its `glViewport` there draws into
  buffers of the new size.
- There is no vertical blank to wait for. `SDL_GL_SetSwapInterval(n)` paces
  the swaps to 60/n a second instead, so a program asking for vsync does not
  spin. -1 (adaptive vsync) is refused.

## Multitexture

`GL_ARB_multitexture` draws up to four textures on one primitive in one
pass: a light map over a wall, a detail texture over a terrain, a decal over
a model. There are four texture units (`GL_MAX_TEXTURE_UNITS_ARB`). Each unit
has its own:
- 1D and 2D bindings and `GL_TEXTURE_1D`/`GL_TEXTURE_2D` enables;
- environment (`glTexEnv`);
- coordinate generation (`glTexGen` and the `GL_TEXTURE_GEN_*` enables);
- texture matrix stack;
- current texture coordinate and coordinate array.

`glActiveTextureARB(GL_TEXTUREi_ARB)` chooses the unit that the texture
calls change. `glMultiTexCoord*ARB(GL_TEXTUREi_ARB, ...)` sets unit i's
coordinate, and `glTexCoord` always sets unit 0's.
`glClientActiveTextureARB` chooses the unit whose coordinate array
`glTexCoordPointer` and `GL_TEXTURE_COORD_ARRAY` mean. The GL 1.3 names
(`glActiveTexture`, `glMultiTexCoord2f`, ...) are the same functions, and
`lglGetProcAddress` (or `SDL_GL_GetProcAddress`) finds both.

A fragment goes through the units in order, unit 0 first. Each unit with a
texture applies its environment to the colour the unit before it made, so
unit 0's `GL_MODULATE` and unit 1's `GL_MODULATE` multiply the colour by
both texels. A unit with no texture passes the colour on unchanged.

```c
glActiveTextureARB(GL_TEXTURE0_ARB);            /* the wall */
glBindTexture(GL_TEXTURE_2D, wall);
glEnable(GL_TEXTURE_2D);
glActiveTextureARB(GL_TEXTURE1_ARB);            /* its light map, over it */
glBindTexture(GL_TEXTURE_2D, lightmap);
glEnable(GL_TEXTURE_2D);
glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

glBegin(GL_QUADS);
glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0, 0); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0, 0); glVertex2f(0, 0);
...
glEnd();
```

`glActiveTextureARB` and `glMultiTexCoord` go into display lists, and
`glPushAttrib(GL_TEXTURE_BIT)` keeps every unit and which unit is active.
### Combining: `GL_EXT_texture_env_combine`

The four classic environments (`GL_MODULATE`, `GL_DECAL`, `GL_BLEND`,
`GL_REPLACE`) are fixed sums. `GL_TEXTURE_ENV_MODE` `GL_COMBINE_EXT` lets a
unit choose its own. RGB and alpha each get a function of up to three
arguments:

| `GL_COMBINE_RGB_EXT`, `GL_COMBINE_ALPHA_EXT` | Result |
|---|---|
| `GL_REPLACE` | a0 |
| `GL_MODULATE` (the default) | a0 × a1 |
| `GL_ADD` | a0 + a1 |
| `GL_ADD_SIGNED_EXT` | a0 + a1 − 0.5 |
| `GL_INTERPOLATE_EXT` | a0 × a2 + a1 × (1 − a2) |

Argument i is `GL_SOURCEi_RGB_EXT` (or `_ALPHA_EXT`), taken as
`GL_OPERANDi_RGB_EXT` (or `_ALPHA_EXT`).
- Sources: `GL_TEXTURE` (the unit's texel), `GL_CONSTANT_EXT` (its
  `GL_TEXTURE_ENV_COLOR`), `GL_PRIMARY_COLOR_EXT` (the fragment's colour
  before any unit), and `GL_PREVIOUS_EXT` (what the unit before made).
- RGB operands: `GL_SRC_COLOR`, `GL_ONE_MINUS_SRC_COLOR`, `GL_SRC_ALPHA` and
  `GL_ONE_MINUS_SRC_ALPHA`. Alpha operands: the last two.

The result is multiplied by `GL_RGB_SCALE_EXT` (or `GL_ALPHA_SCALE`), which
is 1, 2 or 4, and clamped to 0..1. The defaults are sources texture,
previous and constant, operands colour, colour and alpha, and scale 1: the
same as `GL_MODULATE`. As in `GL_ARB_texture_env_combine`, every RGB operand
is taken for argument 2 too, where the EXT text allowed only `GL_SRC_ALPHA`.

```c
/* Fade between two textures by the constant colour's alpha. */
glActiveTextureARB(GL_TEXTURE1_ARB);
glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE_EXT);
glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB_EXT, GL_INTERPOLATE_EXT);
glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB_EXT, GL_TEXTURE);        /* this unit's */
glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB_EXT, GL_PREVIOUS_EXT);   /* unit 0's */
glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE2_RGB_EXT, GL_CONSTANT_EXT);
glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND2_RGB_EXT, GL_SRC_ALPHA);
const GLfloat fade[4] = { 0, 0, 0, 0.3f };
glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, fade);
```

Evaluators make unit 0's coordinate. Feedback reports unit 0's coordinate
too. Only the units up to the last one with a texture cost anything: a
program with one texture draws as fast as before.

## Post-processing

Effects on the finished picture, applied as it leaves the context:
`lglCopyToXRGB`, and so `lglSwapWindow` and SDL's `SDL_GL_SwapWindow`, copy
it out through them. GL itself is unchanged: its buffers, and what
`glReadPixels` reads, are the picture as GL drew it. They are LeptOS's own
(`<GL/lept.h>`); GL 1.1 has nothing of the kind.

```c
lglSetPost(ctx, "fxaa,bloom:0.5,vignette:0.4");   /* 0, or -1: not taken (the chain in force stays) */
lglSetPost(ctx, NULL);                            /* off */
```

A chain is `name[:value]` items, separated by commas. They run in a fixed
order, whatever the order written: first those that look at neighbouring
pixels, each a pass of its own, then those done pixel by pixel in the copy
itself.

| Effect | Value (default) | What |
|---|---|---|
| `fog:d[:RRGGBB]` | 0..10 (2) | fog by distance: mixed with the fog's colour by 1 - e^(-d x distance); the colour is `glClearColor`'s unless given in hex |
| `fxaa` | - | edge antialiasing, FXAA-style: a pixel whose brightness stands out from its neighbours' is blended towards the one across the edge (without full FXAA's search along the edge for its ends) |
| `sharpen:a` | 0..2 (0.5) | c + a x (4c - the 4 neighbours) / 4 |
| `dof:f[:r]` | 0..1 (0.25, 0.2) | depth of field: sharp at distance f, blurred away from it; sharp within r/2, fully blurred from 1.5 r |
| `blur:n` | 1..8 (1) | n passes of a [1 4 6 4 1] / 16 blur, across and down |
| `bloom:s` | 0..2 (0.6) | light spilling round bright parts: what is above 60% in a quarter-size copy, blurred, scaled up and added, times s |
| `pixelate:n` | 2..64 (4) | n x n blocks of their average colour |
| `saturation:s` | 0..4 (1) | mixed with the pixel's brightness; 0 is grey |
| `contrast:c` | 0..4 (1) | around mid-grey |
| `brightness:b` | -1..1 (0) | added |
| `gamma:g` | 0.2..5 (1) | v^(1/g) |
| `vignette:v` | 0..1 (0.3) | darker towards the corners |
| `scanlines:v` | 0..1 (0.3) | every other row darker by v |
| `dither:n` | 2..64 (4) | n levels a channel, with a 4x4 ordered dither |

**Distance.** `fog` and `dof` work on distance, 0 at the near plane and 1 at
the far one, read back from the depth buffer, so they need one (`LGL_DEPTH`,
or `SDL_GL_DEPTH_SIZE`; without it they are refused). The planes come from
`lglSetPostDepth(ctx, near, far)` if the program gave them, else from the
projection in force when the picture is copied out, if that is a
perspective one; else the depth values are used as they are. A program that
draws text or a HUD in `glOrtho` last gives its scene's planes, as gears
does: `lglSetPostDepth(ctx, 5, 60)`.

**A program's own effect.** `lglSetPostCallback(ctx, fn, user)`: `fn(pixels,
depth, width, height, user)` gets the whole picture (0x00RRGGBB, top row
first, to change in place) and each pixel's distance (or `NULL` without a
depth buffer), after the effects that look at neighbours and before those
done pixel by pixel.

**Without changing a program.** `LEPTOS_GL_POST` is read when a context is
made: `LEPTOS_GL_POST="fxaa,vignette:0.4" gears` gives any GL or SDL program
the chain. One that is not taken is said once on stderr. For games, the
Games app sets it (Settings..., Graphics...; [games.md](games.md)) and
applaunch passes it on.

**What it costs**, at 480x360 on a recent PC (gears draws a frame in about
1.2 ms there):

| Chain | ms a frame |
|---|---|
| none (the plain copy) | 0.1 |
| the pixel-by-pixel ones, all together | 1.6 |
| `pixelate` / `fog` / `fxaa` / `sharpen` | 0.8 / 2.0 / 2.4 / 2.9 |
| `bloom` / `blur` | 4.0 / 5.2 |
| `dof` | 12.5 |

Pixels cost more than anything else here too: the cost grows with the
window's area.

## glinfo

`glinfo` tells everything about this OpenGL, in a terminal: what GL and
GLU say of themselves (vendor, renderer, version, extensions), every limit
`glGet` gives (texture size, lights, clip planes, stacks, point and line
sizes, the bits of each buffer), the buffers a context can have, the
post-processing effects with their ranges and defaults, whether
`LEPTOS_GL_POST` is set and taken, and how many threads draw. It draws into a context with no window,
so it runs anywhere (over telnet, in a script).

```
glinfo            the lot, as text
glinfo -b         and a short benchmark: triangles a second, fill rate flat
                  and textured (on all the drawing threads, then on one),
                  and what each effect costs a frame (480x360)
glinfo -j         as JSON
```

The boot tests run `glinfo -b`, so the log then has its figures for the
machine.

## Building a program

With the devkit:

```sh
leptos-cc -O2 -o gears gears.c -lSDL2 -lGL -lm          # through SDL
leptos-cc -O2 -o tri tri.c -lgfx -lGL                   # through <GL/lept.h>
```

`lapp-new c-opengl <name> "<Title>"` makes a pack from the OpenGL template:
a triangle turning in a resizable SDL window. In the source tree, an app
adds `$(GL_CFLAGS)` to its flags in its `app.mk`, as `apps/gears/app.mk`
does. The shared libraries are linked `--as-needed`, so an app calling GL
functions gets `NEEDED libGL.so.1` by itself. On LeptOS itself,
`tcc -lGL` works: the headers are in `/usr/include/GL`.

## How fast

Each pixel costs a few hundred instructions. In a VirtualBox VM with one
CPU on a recent PC, gears runs at about 850 frames a second at 480x360.
With more processors, the pixels are shared out among threads (below).
Keep in mind:

- Pixels cost more than vertices. A smaller window is the biggest speed-up.
- The depth test, blending and texturing each add to every pixel. Enable
  them only around what needs them.
- Display lists save the cost of calling, and nothing of drawing.
- `GL_NEAREST` texturing reads one texel a pixel, `GL_LINEAR` four, and
  `GL_LINEAR_MIPMAP_LINEAR` eight.

## Threads

On a machine with several processors, libGL draws triangles on several
threads, one per processor (at most 8). The picture is the same as on one
thread, bit for bit; a program needs to do nothing.

The framebuffer's rows are dealt out in stripes of 16: with n threads,
stripe s belongs to thread s % n (thread 0 is the program's own). Each
thread draws only the rows of its stripes, so no two threads touch the
same pixel, depth or stencil value, and they need no locks between them.

A drawing command sets its triangles up on the program's thread
(transformed, lit, clipped, their edges and attributes worked out) and
queues them. The next command that could change what a pixel gets
(`glEnable`, `glBindTexture`, `glBlendFunc`, `glClear`, `glReadPixels`, a
swap, a line or a point ...) first has every thread draw its rows of the
queued triangles, in order, and waits for them all. The commands that only
shape vertices (`glBegin`, `glVertex`, `glColor`, `glNormal`,
`glTexCoord`, `glMultiTexCoord`, matrices, lights, materials, vertex
arrays, `glDrawArrays`/`glDrawElements`) do not, so the strips of a
`gluSphere` queue up together. A batch of fewer than 4096 pixels (bounding
boxes) is drawn on the program's thread: waking the others would cost more.

| | |
|---|---|
| `LEPTOS_GL_THREADS=n` | n threads for a program (1: the program's thread alone) |
| `lglGetThreads()` | how many draw now |
| `lglSetThreads(n)` | n for every context of the program; 0: back to the start |

`glinfo` says how many draw; `glinfo -b` times its scenes on all of them
and on one. On 4 emulated processors (QEMU): textured fill 3.2 times as
fast, flat fill 1.6, lit triangles 1.7 (their setup stays on one thread).
Lines, points, `glDrawPixels` and `glBitmap` are drawn on the program's
thread.

## How it is made

`src/user/lib/gl/gl_internal.h` draws the pipeline: vertices in
`vertex.c`, clipping and the viewport in `clip.c`, rasterization in
`raster.c` (a triangle set up as a `struct gl_tri`, then drawn row by
row; `bands.c` shares the rows among threads), the per-fragment operations in `fragment.c`, textures in
`texture.c` (the units' entry points in `multitex.c`), lighting in `light.c`, pixel rectangles in `pixels.c` and
`pixelfmt.c`, display lists in `list.c`, attribute stacks in `attrib.c`,
selection and feedback in `select.c`, and evaluators in `eval.c`. All the
state is one `struct gl_context`. Matrices are column-major, as GL gives
them. The colour buffer's rows are bottom-up, as GL counts them, and
`lglSwapWindow` turns them over.

Display lists hook in at the top of each GL function that a list can hold:
while a list is being made, the function records itself (and runs too, with
`GL_COMPILE_AND_EXECUTE`) instead of drawing. Selection and feedback catch
primitives after clipping, where GL defines them.

## Tests

`gltest` is one of the boot tests (`tests.list`), and runs on the build machine too
(compiled for Linux with AddressSanitizer). It draws into contexts with no
window, reads the pixels back, and compares them with what GL's rules give,
worked out in the test. Its checks cover errors, matrices, coverage
without gaps, depth, shading, perspective-correct interpolation, clipping,
textures and mipmaps, multitexture (each unit's own state, two units on one
quad and their order, coordinate arrays per unit, lists, attributes),
every combine function, source, operand and scale, lights, fog, stencil, blending, pixel transfers,
display lists, attribute stacks, selection, feedback, evaluators, GLU, and
post-processing (each effect against the same sums done in the test, the
order, refused chains, the distance three ways, the callback, the effects
table against what `lglSetPost` takes), and threads (one scene of
everything drawn on 1, 2, 3, 4 and 7 threads: the same colours, depths and
stencil, bit for bit).
`gears -frames 60` is a boot test too, through SDL, and prints its rate, and
again with a post-processing preset (`-preset 3`).

## Files

| File | What |
|---|---|
| `src/user/lib/gl/` | libGL: the pipeline, `GL/lept.h`; `post.c`, post-processing; `bands.c`, threads |
| `src/user/lib/glu/` | libGLU: `project.c`, `mipmap.c`, `quadric.c` |
| `third_party/glheaders/` | `GL/gl.h`, `GL/glext.h`, `KHR/khrplatform.h` (Mesa), `GL/glu.h` (Mesa GLU) |
| `src/user/mk/gl.mk`, `glu.mk` | the build |
| `src/user/mk/sharedlibs.mk`, `mk/libversions.mk` | `libGL.so.1`, `libGLU.so.1` |
| `src/user/lib/sdl2/SDL_leptosvideo.c` | the SDL GL driver |
| `src/user/apps/gltest/` | the test |
| `src/user/apps/gears/`, `src/packs/gears/` | the demo and its pack |
| `src/devkit/templates/c-opengl/` | the devkit template |
