# Alley Demo

A walk down an alley, four times, 30 seconds each, drawn with LeptOS's
OpenGL 1.1 (in software, `docs/opengl.md`) in an SDL 2 window. Each walk
has its own look, and each look uses a different part of GL:

1. **Night Rain.** A city alley at night, after the rain. Sodium lamps
   light one wall orange, a flickering fluorescent tube turns a shutter
   teal, and the rest is blue-black. The wet street mirrors every light in
   long broken streaks. A drizzle still falls, steam rises from a manhole,
   and at the far end a covered passage glows, a figure with an umbrella
   walking into its light. Film grain and a vignette.
2. **Dusk Run.** The alley at sunset in the style of an early-2000s
   console game. A blocky runner jumps crates, collects gems and reaches
   the goal, followed by the camera. Drawn at about 224 lines and scaled
   up by a whole number, with the last frame blended in, scanlines and a
   HUD.
3. **Down the Lane.** The alley as a dream. A path of checkered tiles
   rises into place out of a violet sky. Crooked houses and giant
   mushrooms stand on floating islands, while cards, teacups and bubbles
   drift by. Fairies fly ahead, the walker shrinks halfway, and at the end
   a door of light opens under a giant clock.
4. **Overgrown Lane.** A cobbled lane in late sun: one wall lit warm, the
   other in shade, ivy and red trees closing over it. Beams of light full
   of dust fall through the leaves, giant mushrooms grow between the
   stones, and the lane opens into a hazy clearing where a mossy fountain
   glows teal. The sun flares when nothing hides it.

Everything is made in code (the textures, the models, the font), so the
pack is one 125 KB program. Each level is a function of its time: the
same moment always draws the same picture.

```sh
make          # alleydemo, a LeptOS program (on Linux or WSL, with the devkit)
make lapp     # alleydemo.lapp
sudo pkg install alleydemo.lapp
```

## Keys and options

| Key | |
|---|---|
| Right, Space | the next level |
| Left | the level before |
| P | pause |
| F | frames a second, in the corner |
| Esc | quit |

    alleydemo                 the demo, looping, in a 640x360 window
    alleydemo -level N        start at level N (1-4)
    alleydemo -size WxH       another window size (the window can be resized too)
    alleydemo -fullscreen
    alleydemo -bench          the four levels once, as fast as they draw, then
                              each level's frames a second
    alleydemo -shots DIR      DIR/alley-<level>-<second>.png at 5, 15 and 25
                              seconds into each level, then quits

Every pixel costs time in a software renderer, so a smaller window is
faster. `-bench` shows where LeptOS spends it: run it after a change to
libGL to see what got faster or slower.

## What each level draws with

| GL | Night Rain | Dusk Run | Down the Lane | Overgrown Lane |
|---|---|---|---|---|
| Lighting | 6 lights: a dim blue sky, two sodium spotlights with attenuation, a teal tube that flickers, the passage, a red sign; broad specular on the wet street | 6 lights: sun, sky, neon, a vending machine, lanterns; Gouraud on coarse walls | 5 lights: a soft moonlight, three coloured point lights that fly, one at the door; two-sided lighting on the cards | 4 lights: a low warm sun, a blue sky fill, a teal light in the fountain, a lamp |
| Textures | mipmapped brick, concrete, paving, shutters and asphalt (`gluBuild2DMipmaps`), how wet each spot is in the asphalt's alpha | 64x64 with `GL_NEAREST`, tinted by vertex colour | mipmapped marble; `GL_DECAL` for glowing spots; a 512x128 atlas of card faces | mipmapped cobbles, brick, bark; leaves tinted by a colour array |
| Texture coordinates | the texture matrix moves the clouds | | sphere maps (`glTexGen`) on teacups, brass and bubbles; the texture matrix turns the vortex | the texture matrix scrolls the falling water and turns the pool |
| Fog | `GL_EXP2` | `GL_LINEAR`, the horizon's colour | `GL_EXP` | `GL_LINEAR`, as warm haze |
| Stencil | the road into it, then the mirrored scene only there | | | |
| Clip planes | the mirrored scene cut at the ground | | | |
| Blending | drizzle lines, steam, the street over its reflection, lights added (`GL_ONE`) and stretched in the reflection, grain (`GL_DST_COLOR, GL_SRC_COLOR`) | the last frame over this one, sprites added, a blob shadow | glows, bubbles and trails added; petals | beams of light turned to face the camera, dust, water, lens flares, all added |
| Alpha test | | the fence, graffiti | | leaves, ivy, flowers, iron railings |
| Polygon offset | windows, shutters, the sign's letters, the manhole | decals: windows, shutters, graffiti, the road line | | windows |
| Stipple | | scanlines (`glPolygonStipple`) | dotted trails (`glLineStipple`) | |
| Reading and copying pixels | | the frame into a texture (`glCopyTexSubImage2D`), drawn back scaled up | | the depth buffer at the sun (`glReadPixels`, `GL_DEPTH_COMPONENT`, with `gluProject`): flares only when nothing hides it |
| Evaluators | | | mushroom caps: 4 bicubic patches each (`glMap2f`, `GL_AUTO_NORMAL`, `glEvalMesh2`); trails as Bezier curves (`glMap1f`, `glEvalMesh1`) | mushroom caps |
| Culling | | | cards: one side culled at a time, a texture for each | |
| Vertex arrays | | | | the ground: one interleaved array with colours (`glInterleavedArrays` `GL_T2F_C4F_N3F_V3F`, `glDrawElements`); leaves: separate vertex, normal, colour and texture arrays, `glDrawArrays` a range for each tree as it sways |
| Display lists | walls, road, pavements, props | the whole alley | the houses | walls, windows, trunks, the far trees |
| GLU | spheres, cylinders, disks, the walker's umbrella | cones, barrels, the sun | islands, stems, gills, bubbles, the clock | trunks, roots, lamps, the fountain, its water |
| Primitives | lines, line loops, points, quad strips | flat-shaded triangles (`GL_FLAT`), points | triangles, points, quad strips | indexed triangles, quads, points |
| 2D | vignette (vertex colours) | the HUD | the white light at the end | sun glow and flares, a warm vignette |

Shared by all four: `glPushAttrib`/`glPopAttrib` around the 2D overlays,
`glBitmap` for the frame rate, and a title card drawn in blocks.

Not used: the accumulation buffer (LeptOS has none, so the trails blend the
last frame instead), selection and feedback, logic ops and `glDrawPixels`.
`gltest` covers those.

## Tests

The simulator runs only Lua apps, so this has not run on LeptOS yet.
`test/run_host_tests.sh` builds the demo for Linux or WSL with Mesa as the
GL, without a window (`test/host_main.c`: an EGL context without a surface,
drawing into a framebuffer object), and checks:

- frames 5, 15 and 25 seconds into each level, at 640x360, with no GL
  errors;
- each level looks as it should (`test/check_frames.py`). Night Rain is
  dark but for warm lamps and bright lights, Dusk Run's pixels come in 2x2 blocks (360 lines are
  180 scaled up twice), and Down the
  Lane is colourful, and Overgrown Lane is in warm light. Each check fails
  on the other levels' frames;
- the same moment drawn twice gives the same picture;
- the LeptOS build finds every symbol it needs in LeptOS's libraries.

The frames stay in `test/shots`, to look at. They can be compared with
`alleydemo -shots` on LeptOS: both renderers follow GL's rules, so a large
difference points to a bug in one of them. Mesa's renderer runs much
faster than LeptOS's, so its speed says nothing about LeptOS's.

It needs gcc, Mesa (`libegl1-mesa-dev`, `libgl1-mesa-dev`,
`libglu1-mesa-dev`), zlib and python3.

## Files

| File | |
|---|---|
| `main.c` | the window, keys, `-bench` and `-shots` |
| `demo.c` | the levels in turn, title cards, fades |
| `noir.c`, `retro.c`, `wonder.c`, `lane.c` | the levels |
| `util.c`, `demo.h` | vectors, noise, textures made in code, boxes and grids with normals, mushroom caps, paths, lights, 2D, the font, a PNG writer |
| `test/` | the build for Linux or WSL and its checks |
