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
+ and - zoom, Space pauses, and Esc or q quits. Dragging with the mouse
turns the view too. The frame rate is drawn in the corner with `glBitmap`.

```
glGetString(GL_VENDOR)     "LeptOS"
glGetString(GL_RENDERER)   "LeptOS software rasterizer"
glGetString(GL_VERSION)    "1.1 LeptOS"
glGetString(GL_EXTENSIONS) ""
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
  can be enabled and change nothing, since GL makes them hints.
- Extensions, and anything after 1.1 (3D textures, multitexture, shaders,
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

Each pixel costs a few hundred instructions, and LeptOS uses one CPU. In a
VirtualBox VM on a recent PC, gears runs at about 850 frames a second at
480x360. Keep in mind:

- Pixels cost more than vertices. A smaller window is the biggest speed-up.
- The depth test, blending and texturing each add to every pixel. Enable
  them only around what needs them.
- Display lists save the cost of calling, and nothing of drawing.
- `GL_NEAREST` texturing reads one texel a pixel, `GL_LINEAR` four, and
  `GL_LINEAR_MIPMAP_LINEAR` eight.

## How it is made

`src/user/lib/gl/gl_internal.h` draws the pipeline: vertices in
`vertex.c`, clipping and the viewport in `clip.c`, rasterization in
`raster.c`, the per-fragment operations in `fragment.c`, textures in
`texture.c`, lighting in `light.c`, pixel rectangles in `pixels.c` and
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

`gltest` runs at boot (`/kernel/launch.list`) and on the build machine
(compiled for Linux with AddressSanitizer). It draws into contexts with no
window, reads the pixels back, and compares them with what GL's rules give,
worked out in the test: 121 checks, covering errors, matrices, coverage
without gaps, depth, shading, perspective-correct interpolation, clipping,
textures and mipmaps, lights, fog, stencil, blending, pixel transfers,
display lists, attribute stacks, selection, feedback, evaluators and GLU.
`gears -frames 60` also runs at boot, through SDL, and prints its rate.

## Files

| File | What |
|---|---|
| `src/user/lib/gl/` | libGL: the pipeline, `GL/lept.h` |
| `src/user/lib/glu/` | libGLU: `project.c`, `mipmap.c`, `quadric.c` |
| `third_party/glheaders/` | `GL/gl.h`, `GL/glext.h`, `KHR/khrplatform.h` (Mesa), `GL/glu.h` (Mesa GLU) |
| `src/user/mk/gl.mk`, `glu.mk` | the build |
| `src/user/mk/sharedlibs.mk`, `mk/libversions.mk` | `libGL.so.1`, `libGLU.so.1` |
| `src/user/lib/sdl2/SDL_leptosvideo.c` | the SDL GL driver |
| `src/user/apps/gltest/` | the test |
| `src/user/apps/gears/`, `src/packs/gears/` | the demo and its pack |
| `src/devkit/templates/c-opengl/` | the devkit template |
