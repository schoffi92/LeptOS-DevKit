# Mesh Viewer

A viewer for **MD2**, **OBJ** and **FBX** models on LeptOS, drawn with
LeptOS's OpenGL 1.1. It shows textures, plays MD2 animations (blending
frames for smooth motion), and draws wireframes, normals, a grid and axes.

The viewer itself (the toolbar, the animation bar, the panels, the camera,
the keys) is a Lua script, `main.lua`. Loading and drawing the models is C.

## How it is made

LeptOS's `/bin/lua` cannot load modules written in C, and Lua cannot reach
OpenGL without one. So `meshview` is a small C program that embeds Lua
(`/lib/liblua.so`), gives the script three modules, and runs it:

    meshview main.lua [model files...]

| File | |
|---|---|
| `main.lua` | the viewer: interface, camera, keys, animation |
| `main.c` | the host: starts Lua, adds the modules, runs the script, shows its errors |
| `lwin.c` | module `win`: the window and its GL context, events, 2D drawing, dialogs |
| `lgl.c` | module `gl`: OpenGL 1.1 and GLU calls and constants |
| `lmesh.c` | module `mesh`: loading, textures (PNG, JPEG, TGA, BMP, GIF, WebP, PCX), drawing |
| `mesh.c`, `mesh.h` | the mesh, normals, the MD2 and OBJ loaders |
| `fbx.c` | the FBX loader: binary (zlib arrays too) and ASCII |
| `samples/` | a model in each format, made by `tools/make_samples.py` |

## Using it

| | |
|---|---|
| Left drag | turn the view |
| Right drag (or middle, or Shift + left) | move the view |
| Wheel, `+` `-` | zoom |
| Arrows | turn the view |
| `O` / `K` | open a model / choose a skin (texture) for it |
| `R`, Home | reset the view |
| `W` | solid, wireframe, solid with wireframe |
| `T` `L` `S` `N` | texture, light, smooth shading, normals |
| `G` `A` `Z` | grid, axes, the model stands on Z |
| `U` | turn the model round |
| Space | play or pause the animation |
| PgUp PgDn, `,` `.`, `[` `]` | animation: previous / next, step a frame, slower / faster |
| `I` | the model's details: parts, materials, textures |
| `P` | save the view as a PNG |
| F1 | the keys; Esc closes it, or quits |

The pack offers itself for `.md2`, `.obj` and `.fbx` files, so Files opens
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

`win`:

| | |
|---|---|
| `win.open(w, h, title [, resizable])` | the window, with a GL context made current: `true`, or `nil, err` |
| `win.wait([ms])` | the next event, with the fields of the Lua `gfx` module's (`lua/lua_api.md`): `key`, `mouse`, `close`, `focus`, `resize`, `look`, `timeout` |
| `win.present()` | copy the GL picture into the window (not yet on the screen) |
| `win.fill(x, y, w, h, color)`, `win.text(x, y, s, color [, scale])`, `win.blend(x, y, w, h, color, alpha)` | draw over it, top-left coordinates |
| `win.show()` | put it on the screen |
| `win.textwidth(s [, scale])`, `win.fontscale()`, `win.size()`, `win.clock()` | measuring, the size, milliseconds |
| `win.savepng(path [, x, y, w, h])` | part of the GL picture as a PNG |
| `win.openfile(filter [, dir])`, `win.savefile(...)`, `win.message(text [, level [, buttons]])`, `win.input(prompt [, text])`, `win.home()` | dialogs and the home folder |

`gl`: GL's functions without the `gl` prefix and its constants without
`GL_`: `gl.Enable(gl.DEPTH_TEST)`, `gl.Light(gl.LIGHT0, gl.POSITION, x, y, z, w)`,
`gl.Begin(gl.LINES)`, `gl.Vertex(x, y, z)`, `gl.Color(0xRRGGBB)` or
`gl.Color(r, g, b [, a])`, and GLU's `gl.Perspective`, `gl.LookAt`,
`gl.Ortho2D`, `gl.Project`. The list is at the end of `lgl.c`.

`mesh`:

| | |
|---|---|
| `mesh.load(path)` | a mesh, or `nil, err`; its textures are made in the current GL context (closing the window loses them: the mesh then draws untextured) |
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
