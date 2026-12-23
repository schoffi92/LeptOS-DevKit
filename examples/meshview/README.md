# Mesh Viewer

A viewer for **MD2**, **OBJ** and **FBX** models on LeptOS, drawn with
LeptOS's OpenGL 1.1 in a window of MGF widgets (LeptOS's toolkit,
`docs/mgf.md`). It shows textures, plays MD2 animations (blending frames
for smooth motion), and draws wireframes, normals, a grid and axes.

The viewer itself (the menus, the panel, the camera, the keys) is a Lua
script, `main.lua`, written as any `lua-mgf` app is. Loading and drawing
the models, and the GL view, are C.

## How it is made

LeptOS's `/bin/lua` cannot load modules written in C, and Lua cannot reach
OpenGL without one. So `meshview` is a small C program that embeds Lua
(`/lib/liblua.so`), gives the script three modules, and runs it:

    meshview main.lua [model files...]

| File | |
|---|---|
| `main.lua` | the viewer: the window, menus, panel, camera, keys, animation |
| `main.c` | the host: starts MGF and Lua, adds the modules, runs the script, shows its errors |
| `lmgf.c` | module `mgf`: LeptOS's widgets, a subset of `/bin/lua`'s `mgf` (below) |
| `glview.c` | the widget `glview`: an MGF widget of its own, drawn with OpenGL |
| `lgl.c` | module `gl`: OpenGL 1.1 and GLU calls and constants |
| `lmesh.c` | module `mesh`: loading, textures (PNG, JPEG, TGA, BMP, GIF, WebP, PCX), drawing |
| `mesh.c`, `mesh.h` | the mesh, normals, the MD2 and OBJ loaders |
| `fbx.c` | the FBX loader: binary (zlib arrays too) and ASCII |
| `samples/` | a model in each format, made by `tools/make_samples.py` |

**Why its own `mgf`.** `/bin/lua` carries the `mgf` module built in
(`lua/lua_api.md`, "mgf"), and a program that runs Lua itself cannot load
it. `lmgf.c` is the part of it this viewer uses, with the same names,
arguments and behaviour: widgets are userdata made by their parent's
methods (`col:checkbox("&Grid", true)`), with the program's own fields
(`w.count = 3`) and `w:alive()`; `w:on("changed", fn)` and the other
signals; menus (`mgf.menu()`, `m:add(text, shortcut, fn, opts)`,
`win:menubar():add`); `status:message`; `mgf.message`, `mgf.open_file`,
`mgf.save_file`; `mgf.timer`, `mgf.run`, `mgf.quit`. A handler's error
stops `mgf.run` and comes out of it with its traceback. So `main.lua`
reads like a `lua-mgf` app, and code moves between the two. What it does
not bind (lists, trees, dialogs of your own, `.ui` forms...) is in the full
module.

**A widget of its own, drawn with GL** (`docs/mgf.md`, "A widget of your
own"). MGF has no GL widget, so `glview.c` makes one: a class with a
paint, an event and a size-hint function. It owns a GL context
(`<GL/lept.h>`) the widget's size, resized with it. To paint, it calls the
script's draw function with the context current (only when asked to draw
again, or after a resize), keeps the picture, and copies the part being
painted into the window (`mgf_paint_gfx_begin`, `lglCopyToXRGB`): a menu
closing over the view costs a copy, not a draw. Its mouse, wheel and key
events go to the script; the keys it does not use go on to the window's
menus. In Lua: `parent:glview()`, then `v:on_draw(fn)`, `v:on_input(fn)`,
`v:update()`.

## Using it

| | |
|---|---|
| Left drag in the view | turn it |
| Right drag (or middle, or Shift + left) | move it |
| Wheel, `+` `-` | zoom |
| Arrows | turn the view |
| `O` / `K` | open a model / choose a skin (texture) for it (File) |
| `F5` | load the model again |
| `R`, Home | reset the view |
| `W` | solid, wireframe, solid with wireframe (View) |
| `T` `L` `S` `N` | texture, light, smooth shading, normals |
| `G` `A` `Z` | grid, axes, the model stands on Z |
| `U` | turn the model round |
| Space | play or pause the animation |
| PgUp PgDn, `,` `.`, `[` `]` | animation: previous / next, step a frame, slower / faster |
| `I` | the panel: the model's details and parts, the animation, the view's switches |
| `P` | save the view as a PNG |
| F1 | the keys; Esc (in the view) or Ctrl+Q quits |

The menus hold every command and switch; the panel's check boxes and the
View menu's check marks follow each other. The keys `+ - , . [ ]`, the
arrows, Home and Esc work while the view has the keyboard (click it). The
pack offers itself for `.md2`, `.obj` and `.fbx` files, so Files opens
them with it. Started without a file it shows the sample flag.

## What it reads

- **MD2** (Quake II): every frame, animations by their frame names
  (`run1`...`run6` is the animation `run`), the skin. The skin the file
  names is looked for beside the model (by name, then with any image
  extension, `.pcx` included); `K` picks one by hand. Normals are worked out
  from the faces, smoothed across edges flatter than 60 degrees.
- **OBJ**: `v`, `vt`, `vn`, faces of any size (fanned into triangles),
  negative indices, `mtllib` and `usemtl` with `Kd`, `d`/`Tr` and `map_Kd`.
- **FBX**, binary (any version, packed arrays too) and ASCII (7.x, and
  6.1's plain lists): every mesh, placed by its model and their parents
  (translation, rotation, pre-rotation, scaling, the geometric transform),
  normals and UVs (by vertex, by polygon vertex, direct or indexed),
  materials (diffuse colour, opacity) per polygon, diffuse textures from
  files or embedded in the FBX. Z-up files are turned to Y-up. Skinning and
  animation curves are not applied: an FBX shows its rest pose. FBX 6
  files link their objects by name (`Connect:`), which is not read: their
  meshes come with their own transforms only, without parents, materials
  or textures.

Texture files are found where the model says, beside it, or in a
`textures/` folder beside it, ignoring case.

## The modules, for your own scripts

`mgf`: as `/bin/lua`'s (`lua/lua_api.md`, "mgf"), the part listed above:
`mgf.window`, the widgets `vbox`, `hbox`, `form` (`row`), `panel`,
`groupbox`, `label`, `button`, `checkbox`, `combobox`, `spinbox`,
`slider`, `separator`, `spacer`, `tabs`, `menubar`, `statusbar`, and
`glview`:

| | |
|---|---|
| `parent:glview()` | the GL view; its context is made current then (load meshes after) |
| `v:on_draw(fn)` | `fn(v, width, height)` draws it with GL (set the viewport) |
| `v:on_input(fn)` | `fn(v, e)`: `e.type` `press`, `release`, `move`, `wheel`, `key`, `enter`, `leave`, `focus_in`, `focus_out`; `x`, `y`, `button`, `left`/`right`/`middle`, `wheel`, `scancode`, `extended`, `pressed`, `char`, `shift`/`ctrl`/`alt`. Return true if used |
| `v:update()` | draw it again |
| `v:label_at(x, y, text, 0xRRGGBB)`, `v:clear_labels()` | text over the picture |
| `v:savepng(path)` | the picture as a PNG: `true`, or `nil, err` |

`gl`: GL's functions without the `gl` prefix and its constants without
`GL_`: `gl.Enable(gl.DEPTH_TEST)`, `gl.Light(gl.LIGHT0, gl.POSITION, x, y, z, w)`,
`gl.Begin(gl.LINES)`, `gl.Vertex(x, y, z)`, `gl.Color(0xRRGGBB)` or
`gl.Color(r, g, b [, a])`, and GLU's `gl.Perspective`, `gl.LookAt`,
`gl.Ortho2D`, `gl.Project`. The list is at the end of `lgl.c`.

`mesh`:

| | |
|---|---|
| `mesh.load(path)` | a mesh, or `nil, err`; its textures are made in the current GL context (the glview's) |
| `m:draw([frame [, next [, t [, opts]]]])` | draw frame `frame` blended `t` (0..1) of the way to `next`; `opts.textured = false`, or `opts.color = 0xRRGGBB` for one plain colour |
| `m:drawnormals(frame, next, t, length)` | a line out of each vertex |
| `m:info()` | `format`, `triangles`, `vertices`, `frames`, `parts`, `textures`, `min`, `max`, `center`, `radius`, ... |
| `m:parts()`, `m:anims()`, `m:framename(i)` | materials; animations `{ name, first, last }` |
| `m:settexture(path)` | one texture for the whole model |
| `m:close()` | free it now (also on garbage collection) |

## Building

On Linux (or WSL), with gcc:

    make            # meshview
    make lapp       # meshview.lapp

On Windows without WSL, LLVM's clang and lld build it through Git Bash (an
Android NDK's LLVM will do), and `mkpack` runs in WSL:

    export LLVM_BIN=/c/path/to/llvm/bin
    make CC_WRAP=tools/clang-cc.sh LD_WRAP=tools/lld.sh STRIP=$LLVM_BIN/llvm-strip lapp

Then on LeptOS:

    sudo pkg install meshview.lapp        # --allow-untrusted if it is not signed
    applaunch meshview [model]
