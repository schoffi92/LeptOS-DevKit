-- meshview: look at MD2, OBJ and FBX models, drawn with OpenGL 1.1.
--
-- This script is the whole viewer: the toolbar, the animation bar, the
-- status line, the panels, the camera and the keys. The host program
-- (main.c) gives it three modules written in C:
--   win   the window, its events, 2D drawing over the 3D picture, dialogs
--   gl    OpenGL 1.1 and GLU
--   mesh  loading and drawing the models
--
-- Mouse: left drag turns the view, right (or middle, or Shift+left) drag
-- moves it, the wheel zooms. F1 lists the keys.

local win  = require "win"
local gl   = require "gl"
local mesh = require "mesh"

local floor, min, max, abs = math.floor, math.min, math.max, math.abs
local rad, sin, cos, tan = math.rad, math.sin, math.cos, math.tan

-- The window ----------------------------------------------------------------

local W, H = 960, 640
assert(win.open(W, H, "Mesh Viewer", true))
W, H = win.size()

local S  = win.fontscale()           -- text scale: 2 for the built-in font
local LH = 8 * S                     -- a line of text
local TOOL_H, ANIM_H, STATUS_H = LH + 14, LH + 14, LH + 10
local FOV = 40

local C = {                          -- colours
  bar = 0x1C2028, bar2 = 0x232833, line = 0x343B48, text = 0xE6E9EF, dim = 0x8C95A5,
  button = 0x2C3340, hover = 0x3A4456, on = 0x3D6FB6, on_text = 0xFFFFFF,
  accent = 0x6FA8FF, warn = 0xFFB454, panel = 0x10131A,
}

-- State ---------------------------------------------------------------------

local model, info, parts, anims       -- the loaded model
local file_name = ""
local last_dir = win.home() or "/"

local view = {
  mode = "solid",                     -- solid, wire, both
  texture = true, light = true, smooth = true, normals = false,
  grid = true, axes = false, zup = false, turn = false,
  info = false, help = false,
}
local cam = { yaw = 30, pitch = 20, dist = 10, tx = 0, ty = 0, tz = 0 }

local anim = { index = 1, pos = 1, playing = true, fps = 10 }
local scrub = false

local message, message_until = nil, 0
local render_ms = 0
local need3d, needgui = true, true
local hits = {}                       -- clickable areas of the last drawing
local axis_labels = {}
local mouse = { x = -1, y = -1 }
local drag                           -- { kind = "turn" or "move", x, y }
local hovered                        -- the button under the pointer

local function say(text, seconds)
  message = text
  message_until = win.clock() + (seconds or 4) * 1000
  needgui = true
end

local function basename(p)
  return (p:match("([^/]+)$")) or p
end

local function dirname(p)
  return p:match("^(.*)/[^/]*$") or "."
end

-- The model -----------------------------------------------------------------

local function current_anim()
  return anims and anims[anim.index]
end

local function fit()
  if not info then return end
  cam.yaw, cam.pitch = 30, 20
  cam.tx, cam.ty, cam.tz = 0, 0, 0
  local r = info.radius > 0 and info.radius or 1
  cam.dist = r / tan(rad(FOV / 2)) * 1.15
  need3d = true
end

local function draw_now() end         -- set below; used to show "Loading..."

local function open_model(path)
  say("Loading " .. basename(path) .. "...", 30)
  draw_now()
  local t0 = win.clock()
  local m, err = mesh.load(path)
  if not m then
    message = nil
    win.message("Cannot open " .. basename(path) .. ":\n" .. tostring(err), "error")
    needgui = true
    return false
  end
  if model then model:close() end
  model, info, parts = m, m:info(), m:parts()
  file_name = basename(path)
  last_dir = dirname(path)
  anims = { { name = "all frames", first = 1, last = info.frames } }
  for _, a in ipairs(m:anims()) do
    if #m:anims() > 1 or a.first ~= 1 or a.last ~= info.frames then anims[#anims + 1] = a end
  end
  anim.index = #anims > 1 and 2 or 1
  anim.pos = current_anim().first
  anim.playing = info.frames > 1
  -- MD2 and FBX are turned to stand on y when loaded; Z is for OBJ files that stand on z
  view.zup = false
  fit()
  local ms = floor(win.clock() - t0)
  if info.textures_failed > 0 then
    say(("%d texture(s) could not be read: %s"):format(info.textures_failed,
        info.texture_error or "?"), 8)
  elseif info.format == "MD2" and info.textures == 0 then
    say("No skin found for this model: press K to choose one", 8)
  else
    say(("Loaded in %d ms"):format(ms), 3)
  end
  need3d = true
  return true
end

local function open_dialog()
  local p = win.openfile(".md2,.obj,.fbx", last_dir)
  if p then open_model(p) end
end

local function skin_dialog()
  if not model then return end
  local p = win.openfile(".png,.jpg,.jpeg,.tga,.bmp,.pcx,.gif,.webp", last_dir)
  if not p then return end
  local ok, err = model:settexture(p)
  if ok then
    info, parts = model:info(), model:parts()
    view.texture = true
    say("Texture: " .. basename(p))
  else
    win.message("Cannot use " .. basename(p) .. ":\n" .. tostring(err), "error")
  end
  need3d = true
end

-- Layout --------------------------------------------------------------------

local function animated()
  return info and info.frames > 1
end

-- The 3D area, in window coordinates (top-left).
local function view_rect()
  local bottom = STATUS_H + (animated() and ANIM_H or 0)
  return 0, TOOL_H, W, max(1, H - TOOL_H - bottom)
end

-- 3D ------------------------------------------------------------------------

local function nice_step(x)
  local e = 10 ^ floor(math.log(x, 10))
  local f = x / e
  if f < 2 then return e elseif f < 5 then return 2 * e else return 5 * e end
end

local function background()
  gl.MatrixMode(gl.PROJECTION)
  gl.LoadIdentity()
  gl.Ortho(0, 1, 0, 1, -1, 1)
  gl.MatrixMode(gl.MODELVIEW)
  gl.LoadIdentity()
  gl.Disable(gl.DEPTH_TEST)
  gl.Disable(gl.LIGHTING)
  gl.ShadeModel(gl.SMOOTH)
  gl.Begin(gl.QUADS)
  gl.Color(0x0F1218) gl.Vertex(0, 0) gl.Vertex(1, 0)
  gl.Color(0x2A3242) gl.Vertex(1, 1) gl.Vertex(0, 1)
  gl.End()
end

local function setup_light()
  if view.light then
    gl.Enable(gl.LIGHTING)
    gl.Enable(gl.LIGHT0)
    gl.LightModel(gl.LIGHT_MODEL_TWO_SIDE, 1)
    gl.LightModel(gl.LIGHT_MODEL_AMBIENT, 0.28, 0.28, 0.3, 1)
    gl.Enable(gl.COLOR_MATERIAL)
    gl.ColorMaterial(gl.FRONT_AND_BACK, gl.AMBIENT_AND_DIFFUSE)
    gl.Material(gl.FRONT_AND_BACK, gl.SPECULAR, 0.25, 0.25, 0.25, 1)
    gl.Material(gl.FRONT_AND_BACK, gl.SHININESS, 32)
    -- a light over the viewer's left shoulder: set with the identity
    -- matrix, it moves with the camera
    gl.Light(gl.LIGHT0, gl.POSITION, -0.45, 0.65, 1, 0)
    gl.Light(gl.LIGHT0, gl.DIFFUSE, 0.85, 0.85, 0.82, 1)
    gl.Light(gl.LIGHT0, gl.SPECULAR, 0.5, 0.5, 0.5, 1)
  else
    gl.Disable(gl.LIGHTING)
  end
end

local function draw_grid(r, floor_y)
  local step = nice_step(r / 4)
  local n = math.ceil(r * 1.6 / step)
  local e = n * step
  gl.Disable(gl.LIGHTING)
  gl.Begin(gl.LINES)
  for i = -n, n do
    local p = i * step
    if i == 0 then gl.Color(0x56607A) else gl.Color(0x353C4C) end
    gl.Vertex(p, floor_y, -e) gl.Vertex(p, floor_y, e)
    gl.Vertex(-e, floor_y, p) gl.Vertex(e, floor_y, p)
  end
  gl.End()
end

local function draw_axes(len)
  gl.Disable(gl.LIGHTING)
  gl.Disable(gl.DEPTH_TEST)
  gl.LineWidth(2)
  gl.Begin(gl.LINES)
  gl.Color(0xFF5050) gl.Vertex(0, 0, 0) gl.Vertex(len, 0, 0)
  gl.Color(0x50E060) gl.Vertex(0, 0, 0) gl.Vertex(0, len, 0)
  gl.Color(0x5090FF) gl.Vertex(0, 0, 0) gl.Vertex(0, 0, len)
  gl.End()
  gl.LineWidth(1)
  gl.Enable(gl.DEPTH_TEST)
  axis_labels = {}
  for i, a in ipairs { { "X", len, 0, 0, 0xFF7070 }, { "Y", 0, len, 0, 0x70F080 },
                       { "Z", 0, 0, len, 0x70A8FF } } do
    local x, y, z = gl.Project(a[2] * 1.08, a[3] * 1.08, a[4] * 1.08)
    if x and z < 1 then axis_labels[i] = { a[1], x, H - y, a[5] } end
  end
end

-- the frames to draw now: a, b and how far between them
local function frames_now()
  local a = current_anim()
  if not a then return 1, 1, 0 end
  local f = floor(anim.pos)
  local t = anim.pos - f
  local nxt = f + 1
  if nxt > a.last then nxt = a.first end
  return f, nxt, t
end

local function render3d()
  local vx, vy, vw, vh = view_rect()
  gl.Viewport(0, 0, W, H)
  gl.ClearColor(0.07, 0.08, 0.1)
  gl.Clear(gl.COLOR_BUFFER_BIT + gl.DEPTH_BUFFER_BIT)
  gl.Viewport(vx, H - vy - vh, vw, vh)     -- GL counts from the bottom
  background()
  axis_labels = {}
  if not model then return end

  local r = info.radius > 0 and info.radius or 1
  gl.MatrixMode(gl.PROJECTION)
  gl.LoadIdentity()
  -- the depth range around the model, wherever the view was moved
  local y, p = rad(cam.yaw), rad(cam.pitch)
  local ex = cam.tx - cam.dist * sin(y) * cos(p)
  local ey = cam.ty + cam.dist * sin(p)
  local ez = cam.tz + cam.dist * cos(y) * cos(p)
  local d = math.sqrt(ex * ex + ey * ey + ez * ez)
  gl.Perspective(FOV, vw / vh, max(d - r * 3, r * 0.002), d + r * 4)
  gl.MatrixMode(gl.MODELVIEW)
  gl.LoadIdentity()
  setup_light()
  gl.Translate(0, 0, -cam.dist)
  gl.Rotate(cam.pitch, 1, 0, 0)
  gl.Rotate(cam.yaw, 0, 1, 0)
  gl.Translate(-cam.tx, -cam.ty, -cam.tz)

  local c, mn = info.center, info.min
  local floor_y = view.zup and (mn[3] - c[3]) or (mn[2] - c[2])
  gl.Enable(gl.DEPTH_TEST)
  gl.DepthFunc(gl.LEQUAL)
  gl.Enable(gl.NORMALIZE)
  gl.ShadeModel(view.smooth and gl.SMOOTH or gl.FLAT)
  if view.grid then draw_grid(r, floor_y) end
  if view.light then gl.Enable(gl.LIGHTING) end     -- the grid turned it off

  gl.PushMatrix()
  if view.zup then gl.Rotate(-90, 1, 0, 0) end
  gl.Translate(-c[1], -c[2], -c[3])
  local fa, fb, ft = frames_now()
  if view.mode ~= "wire" then
    if view.mode == "both" then
      gl.Enable(gl.POLYGON_OFFSET_FILL)
      gl.PolygonOffset(1, 1)
    end
    gl.PolygonMode(gl.FRONT_AND_BACK, gl.FILL)
    model:draw(fa, fb, ft, { textured = view.texture })
    gl.Disable(gl.POLYGON_OFFSET_FILL)
  end
  if view.mode ~= "solid" then
    gl.Disable(gl.LIGHTING)
    gl.PolygonMode(gl.FRONT_AND_BACK, gl.LINE)
    model:draw(fa, fb, ft, { color = view.mode == "both" and 0x0B0E14 or 0x9CC8FF })
    gl.PolygonMode(gl.FRONT_AND_BACK, gl.FILL)
  end
  if view.normals then
    gl.Disable(gl.LIGHTING)
    gl.Color(0xFFD040)
    model:drawnormals(fa, fb, ft, r * 0.04)
  end
  if view.axes then draw_axes(r * 0.7) end
  gl.PopMatrix()
end

-- 2D ------------------------------------------------------------------------

local function text_w(s) return win.textwidth(s, S) end

local function add_hit(x, y, w, h, action, id)
  hits[#hits + 1] = { x = x, y = y, w = w, h = h, action = action, id = id }
end

local function inside(x, y, r)
  return x >= r.x and x < r.x + r.w and y >= r.y and y < r.y + r.h
end

local function button(x, y, label, on, action, id)
  local w = text_w(label) + 14
  local h = LH + 8
  if x + w > W - 4 then return x end   -- no room: the key still works
  local hover = inside(mouse.x, mouse.y, { x = x, y = y, w = w, h = h })
  win.fill(x, y, w, h, on and C.on or hover and C.hover or C.button)
  win.text(x + 7, y + 4, label, on and C.on_text or C.text, S)
  add_hit(x, y, w, h, action, id)
  return x + w + 4
end

local function cycle_mode()
  view.mode = view.mode == "solid" and "wire" or view.mode == "wire" and "both" or "solid"
  need3d = true
end

local function toggle(key)
  return function() view[key] = not view[key]; need3d = true end
end

local function reset() fit() end

local function save_png()
  local p = win.savefile(".png", last_dir)
  if not p then return end
  if not p:lower():match("%.png$") then p = p .. ".png" end
  local x, y, w, h = view_rect()
  local ok, err = win.savepng(p, x, y, w, h)
  if ok then say("Saved " .. p) else win.message("Cannot save:\n" .. tostring(err), "error") end
end

local MODE_LABEL = { solid = "Solid", wire = "Wire", both = "Solid+Wire" }

local function toolbar()
  win.fill(0, 0, W, TOOL_H, C.bar)
  win.fill(0, TOOL_H - 1, W, 1, C.line)
  local y = (TOOL_H - LH - 8) // 2
  local x = 6
  x = button(x, y, "Open", false, open_dialog)
  x = button(x, y, "Skin", false, skin_dialog)
  x = button(x, y, "Reset", false, reset)
  x = x + 8
  x = button(x, y, MODE_LABEL[view.mode], view.mode ~= "solid", cycle_mode)
  x = button(x, y, "Texture", view.texture, toggle "texture")
  x = button(x, y, "Light", view.light, toggle "light")
  x = button(x, y, "Smooth", view.smooth, toggle "smooth")
  x = button(x, y, "Normals", view.normals, toggle "normals")
  x = button(x, y, "Grid", view.grid, toggle "grid")
  x = button(x, y, "Axes", view.axes, toggle "axes")
  x = button(x, y, "Z up", view.zup, toggle "zup")
  x = button(x, y, "Turn", view.turn, toggle "turn")
  x = x + 8
  x = button(x, y, "Info", view.info, function() view.info = not view.info end)
  x = button(x, y, "PNG", false, save_png)
  button(x, y, "?", view.help, function() view.help = not view.help end)
end

local function prev_anim()
  if not anims then return end
  anim.index = anim.index > 1 and anim.index - 1 or #anims
  anim.pos = current_anim().first
  need3d = true
end

local function next_anim()
  if not anims then return end
  anim.index = anim.index < #anims and anim.index + 1 or 1
  anim.pos = current_anim().first
  need3d = true
end

local function play_pause()
  if animated() then anim.playing = not anim.playing; needgui = true end
end

local function speed(d)
  anim.fps = max(1, min(60, anim.fps + d))
  needgui = true
end

local slider = { x = 0, y = 0, w = 0, h = 0 }

local function scrub_to(x)
  local a = current_anim()
  local n = a.last - a.first + 1
  local f = (x - slider.x) / max(1, slider.w)
  anim.pos = a.first + max(0, min(n - 1, floor(f * n)))
  need3d = true
end

local function animbar()
  local top = H - STATUS_H - ANIM_H
  win.fill(0, top, W, ANIM_H, C.bar2)
  win.fill(0, top, W, 1, C.line)
  local y = top + (ANIM_H - LH - 8) // 2
  local a = current_anim()
  local x = 6
  x = button(x, y, "<", false, prev_anim)
  local name = ("%s  %d-%d"):format(a.name, a.first, a.last)
  local nw = max(text_w(name), text_w("MMMMMMMMMMMM 000-000"))
  win.text(x + 6, y + 4, name, C.text, S)
  x = x + nw + 12
  x = button(x, y, ">", false, next_anim)
  x = button(x, y, anim.playing and "Pause" or "Play", anim.playing, play_pause)
  x = button(x, y, "-", false, function() speed(-2) end)
  local fps = ("%d fps"):format(anim.fps)
  win.text(x + 4, y + 4, fps, C.dim, S)
  x = x + text_w("00 fps") + 12
  x = button(x, y, "+", false, function() speed(2) end)
  -- the frames of this animation: click or drag to show one
  local sx, sw = x + 10, W - x - 20
  if sw > 40 then
    slider = { x = sx, y = y, w = sw, h = LH + 8 }
    win.fill(sx, y + (LH + 8) // 2 - 2, sw, 4, C.line)
    local n = a.last - a.first + 1
    if n <= sw // 4 then
      for i = 0, n - 1 do
        win.fill(sx + floor(i * sw / n), y + (LH + 8) // 2 - 5, 1, 10, C.dim)
      end
    end
    local f = (anim.pos - a.first) / n
    local kx = sx + floor(f * sw)
    win.fill(kx - 3, y + 1, 7, LH + 6, C.accent)
    add_hit(sx - 4, y, sw + 8, LH + 8, function(px) scrub = true; scrub_to(px) end, "slider")
  end
end

local function statusbar()
  local y = H - STATUS_H
  win.fill(0, y, W, STATUS_H, C.bar)
  win.fill(0, y, W, 1, C.line)
  local ty = y + (STATUS_H - LH) // 2
  local right
  if model then
    local fa = frames_now()
    right = info.frames > 1 and ("frame %d/%d  %d ms"):format(fa, info.frames, render_ms)
            or ("%d ms"):format(render_ms)
  else
    right = ""
  end
  local rw = text_w(right)
  win.text(W - rw - 8, ty, right, C.dim, S)
  local left
  if message then
    left = message
  elseif model then
    left = ("%s  %s  %d triangles  %d vertices  %d part%s"):format(file_name, info.format,
      info.triangles, info.vertices, info.parts, info.parts == 1 and "" or "s")
  else
    left = "No model. Press O, or the Open button."
  end
  win.text(8, ty, left, message and C.warn or C.text, S)
end

local function fmt(n)
  if abs(n) >= 100 then return ("%.0f"):format(n) end
  if abs(n) >= 1 then return ("%.2f"):format(n) end
  return ("%.3g"):format(n)
end

local function info_panel()
  local _, vy, _, vh = view_rect()
  local pw = min(W - 20, 40 * 4 * S + 20)
  local px, py = W - pw - 10, vy + 10
  local lines = {
    { file_name, C.accent },
    { ("Format       %s"):format(info.format) },
    { ("Triangles    %d"):format(info.triangles) },
    { ("Vertices     %d"):format(info.vertices) },
    { ("Frames       %d"):format(info.frames) },
    { ("Animations   %d"):format(math.max(0, #anims - 1)) },
    { ("Normals      %s"):format(info.file_normals and "from the file" or "made here") },
    { ("Tex. coords  %s"):format(info.texcoords and "yes" or "no") },
    { ("Textures     %d%s"):format(info.textures,
        info.textures_failed > 0 and (" (%d failed)"):format(info.textures_failed) or "") },
    { ("Size         %s x %s x %s"):format(fmt(info.max[1] - info.min[1]),
        fmt(info.max[2] - info.min[2]), fmt(info.max[3] - info.min[3])) },
  }
  if info.skin then lines[#lines + 1] = { "Skin         " .. basename(info.skin) } end
  lines[#lines + 1] = { "" }
  lines[#lines + 1] = { ("Parts (%d)"):format(#parts), C.accent }
  local room = max(0, floor((vh - 20) / (LH + 4)) - #lines - 1)
  for i, p in ipairs(parts) do
    if i > room then
      lines[#lines + 1] = { ("... and %d more"):format(#parts - i + 1), C.dim }
      break
    end
    local tex = p.texture and ("  " .. basename(p.texture) .. (p.textured and "" or " (failed)")) or ""
    lines[#lines + 1] = { ("   %s  %d%s"):format(p.name ~= "" and p.name or "-", p.triangles, tex),
                          nil, p.color }
  end
  local ph = #lines * (LH + 4) + 16
  win.blend(px, py, pw, ph, C.panel, 210)
  win.fill(px, py, pw, 1, C.line)
  for i, l in ipairs(lines) do
    local y = py + 8 + (i - 1) * (LH + 4)
    if l[3] then win.fill(px + 10, y + 1, LH - 2, LH - 2, l[3]) end
    win.text(px + 10, y, l[1], l[2] or C.text, S)
  end
end

local HELP = {
  { "Mouse",          "" },
  { "  Left drag",    "turn the view" },
  { "  Right drag",   "move the view (also Shift+left, middle)" },
  { "  Wheel",        "zoom" },
  { "Keys",           "" },
  { "  O / K",        "open a model / choose a skin" },
  { "  Arrows",       "turn the view;  + -  zoom" },
  { "  R or Home",    "reset the view" },
  { "  W",            "solid, wireframe, both" },
  { "  T L S N",      "texture, light, smooth, normals" },
  { "  G A Z",        "grid, axes, model stands on Z" },
  { "  U",            "turn the model round and round" },
  { "  Space",        "play or pause the animation" },
  { "  PgUp PgDn",    "previous / next animation" },
  { "  , .",          "step a frame back / on" },
  { "  [ ]",          "slower / faster" },
  { "  I  P",         "model info;  save the view as PNG" },
  { "  F1  Esc",      "this help;  quit" },
}

local function help_panel()
  local cw = text_w("M")
  local pw = min(W - 40, 54 * cw)
  local ph = #HELP * (LH + 4) + 24
  local px, py = (W - pw) // 2, max(TOOL_H + 8, (H - ph) // 2)
  win.blend(px, py, pw, ph, C.panel, 225)
  win.fill(px, py, pw, 2, C.accent)
  for i, h in ipairs(HELP) do
    local y = py + 12 + (i - 1) * (LH + 4)
    local head = h[2] == ""
    win.text(px + 14, y, h[1], head and C.accent or C.text, S)
    win.text(px + 14 + 13 * cw, y, h[2], C.dim, S)
  end
end

local function empty_hint()
  local _, vy, _, vh = view_rect()
  local t1 = "Mesh Viewer"
  local t2 = "MD2, OBJ and FBX models, drawn with OpenGL 1.1"
  local t3 = "Press O or click Open to choose a model"
  win.text((W - win.textwidth(t1, S * 2)) // 2, vy + vh // 2 - 4 * LH, t1, C.text, S * 2)
  win.text((W - text_w(t2)) // 2, vy + vh // 2 - LH, t2, C.dim, S)
  win.text((W - text_w(t3)) // 2, vy + vh // 2 + LH, t3, C.accent, S)
end

local function draw_gui()
  hits = {}
  toolbar()
  if animated() then animbar() end
  statusbar()
  for _, l in pairs(axis_labels) do win.text(floor(l[2]) + 3, floor(l[3]) - LH // 2, l[1], l[4], S) end
  if not model then empty_hint() end
  if model and view.info then info_panel() end
  if view.help then help_panel() end
end

local function draw(force3d)
  if need3d or force3d then
    local t0 = win.clock()
    render3d()
    win.present()
    render_ms = floor(win.clock() - t0 + 0.5)
  else
    win.present()                     -- the last picture again, under a new interface
  end
  draw_gui()
  win.show()
  need3d, needgui = false, false
end

draw_now = function() draw(true) end

-- Input ---------------------------------------------------------------------

local function step_frame(d)
  local a = current_anim()
  if not a then return end
  anim.playing = false
  local f = floor(anim.pos) + d
  if f > a.last then f = a.first elseif f < a.first then f = a.last end
  anim.pos = f
  need3d = true
end

local function orbit(dyaw, dpitch)
  cam.yaw = (cam.yaw + dyaw) % 360
  cam.pitch = max(-89, min(89, cam.pitch + dpitch))
  need3d = true
end

local function zoom(f)
  cam.dist = max(1e-4, cam.dist * f)
  need3d = true
end

local function pan(dx, dy)
  local _, _, _, vh = view_rect()
  local s = 2 * cam.dist * tan(rad(FOV / 2)) / vh
  local y, p = rad(cam.yaw), rad(cam.pitch)
  local rx, rz = cos(y), sin(y)                      -- the camera's right, in the world
  local ux, uy, uz = sin(y) * sin(p), cos(p), -cos(y) * sin(p)   -- and its up
  cam.tx = cam.tx - rx * dx * s + ux * dy * s
  cam.ty = cam.ty + uy * dy * s
  cam.tz = cam.tz - rz * dx * s + uz * dy * s
  need3d = true
end

local KEYS = {
  o = open_dialog, k = skin_dialog, r = reset, w = cycle_mode,
  t = toggle "texture", l = toggle "light", s = toggle "smooth", n = toggle "normals",
  g = toggle "grid", a = toggle "axes", z = toggle "zup", u = toggle "turn",
  i = function() view.info = not view.info; needgui = true end,
  p = save_png,
  ["+"] = function() zoom(1 / 1.15) end, ["="] = function() zoom(1 / 1.15) end,
  ["-"] = function() zoom(1.15) end,
  [","] = function() step_frame(-1) end, ["."] = function() step_frame(1) end,
  ["["] = function() speed(-2) end, ["]"] = function() speed(2) end,
  [" "] = play_pause,
}

local SCAN = {
  [0x4B] = function() orbit(-10, 0) end, [0x4D] = function() orbit(10, 0) end,
  [0x48] = function() orbit(0, -8) end, [0x50] = function() orbit(0, 8) end,
  [0x49] = prev_anim, [0x51] = next_anim, [0x47] = reset,
  [0x3B] = function() view.help = not view.help; needgui = true end,
}

local running = true

local function on_key(e)
  if not e.pressed then return end
  if e.scancode == 0x01 then                           -- Esc: close the help, else quit
    if view.help then view.help = false; needgui = true else running = false end
    return
  end
  local f = SCAN[e.scancode]
  if not f and e.char then f = KEYS[e.char:lower()] end
  if f then f() end
  if view.help and e.scancode ~= 0x3B then view.help = false; needgui = true end
end

local function on_mouse(e)
  local moved = e.x ~= mouse.x or e.y ~= mouse.y
  mouse.x, mouse.y = e.x, e.y
  if e.kind == "press" then
    if view.help then view.help = false; needgui = true; return end
    for _, h in ipairs(hits) do
      if inside(e.x, e.y, h) then
        if e.left then h.action(e.x) end
        needgui = true
        return
      end
    end
    local _, vy, _, vh = view_rect()
    if e.y >= vy and e.y < vy + vh and model then
      local kind = (e.right or e.middle) and "move" or "turn"
      drag = { kind = kind, x = e.x, y = e.y }
    end
  elseif e.kind == "release" then
    if not (e.left or e.right or e.middle) then drag, scrub = nil, false end
  elseif e.kind == "move" then
    if scrub and e.left then
      scrub_to(e.x)
    elseif drag and (e.left or e.right or e.middle) then
      local dx, dy = e.x - drag.x, e.y - drag.y
      drag.x, drag.y = e.x, e.y
      if drag.kind == "move" or e.right or e.middle then
        pan(dx, dy)
      else
        orbit(dx * 0.4, dy * 0.4)
      end
    elseif moved then
      local over
      for i, h in ipairs(hits) do
        if inside(e.x, e.y, h) then over = i; break end
      end
      if over ~= hovered then hovered = over; needgui = true end   -- hover highlight

    end
  elseif e.kind == "wheel" then
    zoom(1.12 ^ (e.wheel or 0))
  end
end

-- Shift+left drag moves the view: the key events tell us about Shift
local shift = false
local base_on_mouse = on_mouse
on_mouse = function(e)
  if e.kind == "press" and e.left and shift then
    base_on_mouse(e)
    if drag then drag.kind = "move" end
    return
  end
  base_on_mouse(e)
end

-- Main loop -----------------------------------------------------------------

for i = 1, #arg do
  if open_model(arg[i]) then break end
end

local FRAME = 1000 / 30
local last = win.clock()
draw(true)
local last_draw = win.clock()

while running do
  local busy = (model and ((anim.playing and animated()) or view.turn))
  local timeout
  if need3d or needgui then
    timeout = 1                       -- take what is waiting first, then draw
  elseif busy then
    timeout = max(1, floor(last + FRAME - win.clock()))
  elseif message then
    timeout = 250
  end
  local e = win.wait(timeout)
  if e.type == "close" then
    running = false
  elseif e.type == "key" then
    if e.scancode == 0x2A or e.scancode == 0x36 then shift = e.pressed end
    on_key(e)
  elseif e.type == "mouse" then
    on_mouse(e)
  elseif e.type == "resize" then
    W, H = e.width, e.height
    need3d = true
  elseif e.type == "focus" and not e.focused then
    drag, scrub, shift = nil, false, false
  end

  local now = win.clock()
  if message and now > message_until then message = nil; needgui = true end
  if busy and now - last >= FRAME then
    local dt = min(0.2, (now - last) / 1000)
    last = now
    if anim.playing and animated() and not scrub then
      local a = current_anim()
      anim.pos = anim.pos + dt * anim.fps
      local n = a.last - a.first + 1
      if anim.pos >= a.last + 1 then anim.pos = a.first + (anim.pos - a.first) % n end
    end
    if view.turn then cam.yaw = (cam.yaw + dt * 25) % 360 end
    need3d = true
  elseif not busy then
    last = now
  end
  -- draw once the events are all taken (or at least every 100 ms)
  if running and (need3d or needgui) and (e.type == "timeout" or win.clock() - last_draw > 100) then
    draw()
    last_draw = win.clock()
  end
end

if model then model:close() end
win.close()
