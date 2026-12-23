-- meshview: look at MD2, OBJ and FBX models, drawn with OpenGL 1.1.
--
-- This script is the whole viewer, on MGF, LeptOS's widgets: a menu bar,
-- the 3D view, a panel beside it (the model, its animations, the view's
-- switches) and a status bar. The host program (main.c) gives it three
-- modules written in C:
--   mgf   LeptOS's widgets: the part of /bin/lua's mgf module used here,
--         with the same names (devkit lua/lua_api.md, "mgf"), and one
--         widget of meshview's own, parent:glview(), drawn with GL
--   gl    OpenGL 1.1 and GLU
--   mesh  loading and drawing the models
--
-- Mouse in the view: left drag turns it, right (or middle, or Shift+left)
-- drag moves it, the wheel zooms. Help > Keys lists the keys.

local mgf  = require "mgf"
local gl   = require "gl"
local mesh = require "mesh"

local floor, min, max, abs = math.floor, math.min, math.max, math.abs
local rad, sin, cos, tan = math.rad, math.sin, math.cos, math.tan

local FOV = 40
local MESHES = ".md2,.obj,.fbx"
local IMAGES = ".png,.jpg,.jpeg,.tga,.bmp,.pcx,.gif,.webp"

-- State ---------------------------------------------------------------------

local model, info, parts, anims       -- the loaded model
local model_path
local last_dir                        -- where the dialogs start (nil: their choice)

local view = {
  mode = "solid",                     -- solid, wire, both
  texture = true, light = true, smooth = true, normals = false,
  grid = true, axes = false, zup = false, turn = false, panel = true,
}
local cam = { yaw = 30, pitch = 20, dist = 10, tx = 0, ty = 0, tz = 0 }
local anim = { index = 1, pos = 1, playing = true, fps = 10 }
local render_ms = 0
local drag                            -- { kind = "turn" or "move", x, y }
local syncing = false                 -- setting widgets ourselves: their signals wait

local function basename(p) return (p:match("([^/]+)$")) or p end
-- The folder of an absolute path ("/a/b.obj" -> "/a", "/b.obj" -> "/"), or
-- nil: the dialogs take only an absolute folder.
local function dirname(p)
  local d = p:match("^(/.*)/[^/]*$")
  if d then return d end
  if p:match("^/[^/]*$") then return "/" end
  return nil
end

-- The window ----------------------------------------------------------------

local win = assert(mgf.window("Mesh Viewer", 1000, 680, "resizable"))
local bar = win:menubar()
local body = win:hbox():set_margins(0):set_spacing(0)
local glv = body:glview():set_stretch(1)     -- meshview's own widget (glview.c)
local side = body:vbox():set_margins(8):set_size_hint(290, -1)
local status = win:statusbar()

-- The status bar: a message for a while, else the model's summary.
local message, message_timer

local function summary()
  if not model then return "No model. File > Open, or press O." end
  local frame = info.frames > 1 and ("   frame %d/%d"):format(floor(anim.pos), info.frames) or ""
  return ("%s   %s   %d triangles   %d vertices   %d part%s%s   %d ms"):format(
    basename(model_path), info.format, info.triangles, info.vertices, info.parts,
    info.parts == 1 and "" or "s", frame, render_ms)
end

local function show_status()
  status:message(message or summary())
end

local function say(text, seconds)
  message = text
  if message_timer then mgf.timer_stop(message_timer) end
  message_timer = mgf.timer(floor((seconds or 4) * 1000), function()
    message, message_timer = nil, nil
    show_status()
  end)
  show_status()
end

-- The panel -----------------------------------------------------------------

local anim_box = side:groupbox("Animation")
local anim_combo = anim_box:combobox()
local anim_buttons = anim_box:hbox()
local prev_button = anim_buttons:button("<")
local play_button = anim_buttons:button("&Pause"):set_stretch(1)
local next_button = anim_buttons:button(">")
local frame_slider = anim_box:slider(1, 2, 1)
local speed_form = anim_box:form()
local fps_spin = speed_form:spinbox(1, 60, anim.fps)
speed_form:row("&Speed (fps):", fps_spin)

local tabs = side:tabs():set_stretch(1)
local model_box = tabs:add("&Model")
local model_name = model_box:label("")
local facts = model_box:form()
local fact = {}
for _, k in ipairs { "Format", "Triangles", "Vertices", "Frames", "Normals",
                     "Texcoords", "Textures", "Size", "Skin" } do
  fact[k] = facts:label("-")
  facts:row(k .. ":", fact[k])
end
model_box:separator()
local parts_box = model_box:vbox()
local part_labels = {}
model_box:spacer()

local view_box = tabs:add("&View")
local mode_combo = view_box:combobox()
for _, t in ipairs { "Solid", "Wireframe", "Solid and wireframe" } do mode_combo:add(t) end
local MODES = { "solid", "wire", "both" }
local checks = {}
local CHECKS = {
  { "texture", "&Texture", "T" }, { "light", "&Light", "L" }, { "smooth", "S&mooth shading", "S" },
  { "normals", "&Normals", "N" }, { "grid", "&Grid", "G" }, { "axes", "&Axes", "A" },
  { "zup", "Stands on &Z", "Z" }, { "turn", "T&urn round", "U" },
}
for _, c in ipairs(CHECKS) do checks[c[1]] = view_box:checkbox(c[2], view[c[1]]) end
view_box:spacer()

-- The menus -----------------------------------------------------------------

local file_menu, view_menu, anim_menu, help_menu = mgf.menu(), mgf.menu(), mgf.menu(), mgf.menu()
local items = {}                      -- view switches' menu items, by key
local mode_items = {}

-- A view switch set from anywhere: the state, its check box, its menu item.
local function set_view(key, on)
  view[key] = on
  syncing = true
  if checks[key] then checks[key]:set_checked(on) end
  if items[key] then view_menu:set_checked(items[key], on) end
  syncing = false
  if key == "panel" then side:set_visible(on) end
  glv:update()
end

local function set_mode(mode)
  view.mode = mode
  syncing = true
  for i, m in ipairs(MODES) do
    if m == mode then mode_combo:set_value(i) end
    view_menu:set_checked(mode_items[m], m == mode)
  end
  syncing = false
  glv:update()
end

local function cycle_mode()
  set_mode(view.mode == "solid" and "wire" or view.mode == "wire" and "both" or "solid")
end

-- The model -----------------------------------------------------------------

local function current_anim()
  return anims and anims[anim.index]
end

local function animated()
  return info and info.frames > 1
end

local function fit()
  if not info then return end
  cam.yaw, cam.pitch = 30, 20
  cam.tx, cam.ty, cam.tz = 0, 0, 0
  local r = info.radius > 0 and info.radius or 1
  cam.dist = r / tan(rad(FOV / 2)) * 1.15
  glv:update()
end

local function fmt(n)
  if abs(n) >= 100 then return ("%.0f"):format(n) end
  if abs(n) >= 1 then return ("%.2f"):format(n) end
  return ("%.3g"):format(n)
end

local function show_model_facts()
  local function set(k, v) fact[k]:set_text(v) end
  set("Format", info.format)
  set("Triangles", tostring(info.triangles))
  set("Vertices", tostring(info.vertices))
  set("Frames", tostring(info.frames))
  set("Normals", info.file_normals and "from the file" or "made here")
  set("Texcoords", info.texcoords and "yes" or "no")
  set("Textures", info.textures .. (info.textures_failed > 0 and
      (" (%d failed)"):format(info.textures_failed) or ""))
  set("Size", ("%s x %s x %s"):format(fmt(info.max[1] - info.min[1]),
      fmt(info.max[2] - info.min[2]), fmt(info.max[3] - info.min[3])))
  set("Skin", info.skin and basename(info.skin) or "-")
  model_name:set_text(basename(model_path))
  for _, l in ipairs(part_labels) do l:destroy() end
  part_labels = {}
  for i, p in ipairs(parts) do
    if i > 8 then
      part_labels[#part_labels + 1] = parts_box:label(("... and %d more parts"):format(#parts - 8))
      break
    end
    local tex = p.texture and ("  " .. basename(p.texture) .. (p.textured and "" or " (failed)")) or ""
    part_labels[#part_labels + 1] =
      parts_box:label(("%s  %d%s"):format(p.name ~= "" and p.name or "-", p.triangles, tex))
  end
end

-- The animation controls follow the state.
local function show_anim()
  local a = current_anim()
  anim_box:set_visible(animated() and true or false)
  if not a then return end
  syncing = true
  anim_combo:set_value(anim.index)
  frame_slider:set_range(a.first, max(a.first + 1, a.last))
  frame_slider:set_value(floor(anim.pos))
  play_button:set_text(anim.playing and "&Pause" or "&Play")
  fps_spin:set_value(anim.fps)
  syncing = false
end

local tick_timer
local function tick()
  local dt = 1 / 30
  if anim.playing and animated() then
    local a = current_anim()
    local n = a.last - a.first + 1
    anim.pos = anim.pos + dt * anim.fps
    if anim.pos >= a.last + 1 then anim.pos = a.first + (anim.pos - a.first) % n end
    syncing = true
    frame_slider:set_value(floor(anim.pos))
    syncing = false
  end
  if view.turn then cam.yaw = (cam.yaw + dt * 25) % 360 end
  glv:update()
end

-- Redraw 30 times a second while something moves, and not otherwise.
local function update_timer()
  local busy = model and ((anim.playing and animated()) or view.turn)
  if busy and not tick_timer then
    tick_timer = mgf.timer(33, tick, true)
  elseif not busy and tick_timer then
    mgf.timer_stop(tick_timer)
    tick_timer = nil
  end
end

local function open_model(path)
  status:message("Loading " .. basename(path) .. "...")
  win:repaint()
  local t0 = os.clock()
  local m, err = mesh.load(path)
  if not m then
    show_status()
    mgf.message(win, "error", "ok", "Cannot open " .. basename(path) .. ":\n" .. tostring(err))
    return false
  end
  if model then model:close() end
  model, info, parts = m, m:info(), m:parts()
  model_path = path
  last_dir = dirname(path)
  win:set_text(basename(path) .. " - Mesh Viewer")
  anims = { { name = "all frames", first = 1, last = info.frames } }
  local list = m:anims()
  for _, a in ipairs(list) do
    if #list > 1 or a.first ~= 1 or a.last ~= info.frames then anims[#anims + 1] = a end
  end
  syncing = true
  anim_combo:clear()
  for _, a in ipairs(anims) do anim_combo:add(("%s  %d-%d"):format(a.name, a.first, a.last)) end
  syncing = false
  anim.index = #anims > 1 and 2 or 1
  anim.pos = current_anim().first
  anim.playing = info.frames > 1
  set_view("zup", false)              -- MD2 and FBX stand on y once loaded; Z is for OBJ files
  show_model_facts()
  show_anim()
  update_timer()
  fit()
  local ms = floor((os.clock() - t0) * 1000)
  if info.textures_failed > 0 then
    say(("%d texture(s) could not be read: %s"):format(info.textures_failed,
        info.texture_error or "?"), 8)
  elseif info.format == "MD2" and info.textures == 0 then
    say("No skin found for this model: File > Choose skin (K)", 8)
  else
    say(("Loaded in %d ms"):format(ms), 3)
  end
  return true
end

local function open_dialog()
  local p = mgf.open_file(win, MESHES, last_dir)
  if p then open_model(p) end
end

local function reload()
  if model_path then open_model(model_path) end
end

local function skin_dialog()
  if not model then return end
  local p = mgf.open_file(win, IMAGES, last_dir)
  if not p then return end
  local ok, err = model:settexture(p)
  if ok then
    info, parts = model:info(), model:parts()
    show_model_facts()
    set_view("texture", true)
    say("Texture: " .. basename(p))
  else
    mgf.message(win, "error", "ok", "Cannot use " .. basename(p) .. ":\n" .. tostring(err))
  end
end

local function save_png()
  local p = mgf.save_file(win, ".png", last_dir)
  if not p then return end
  if not p:lower():match("%.png$") then p = p .. ".png" end
  local ok, err = glv:savepng(p)
  if ok then say("Saved " .. p) else mgf.message(win, "error", "ok", "Cannot save:\n" .. tostring(err)) end
end

-- Animation -----------------------------------------------------------------

local function set_anim(i)
  if not anims then return end
  anim.index = (i - 1) % #anims + 1
  anim.pos = current_anim().first
  show_anim()
  glv:update()
end

local function play_pause()
  if not animated() then return end
  anim.playing = not anim.playing
  show_anim()
  update_timer()
end

local function step_frame(d)
  local a = current_anim()
  if not a or not animated() then return end
  anim.playing = false
  local f = floor(anim.pos) + d
  if f > a.last then f = a.first elseif f < a.first then f = a.last end
  anim.pos = f
  show_anim()
  update_timer()
  glv:update()
end

local function speed(d)
  anim.fps = max(1, min(60, anim.fps + d))
  show_anim()
end

-- The camera ----------------------------------------------------------------

local function orbit(dyaw, dpitch)
  cam.yaw = (cam.yaw + dyaw) % 360
  cam.pitch = max(-89, min(89, cam.pitch + dpitch))
  glv:update()
end

local function zoom(f)
  cam.dist = max(1e-4, cam.dist * f)
  glv:update()
end

local function pan(dx, dy)
  local _, _, _, vh = glv:geometry()
  local s = 2 * cam.dist * tan(rad(FOV / 2)) / max(1, vh)
  local y, p = rad(cam.yaw), rad(cam.pitch)
  local rx, rz = cos(y), sin(y)                      -- the camera's right, in the world
  local ux, uy, uz = sin(y) * sin(p), cos(p), -cos(y) * sin(p)   -- and its up
  cam.tx = cam.tx - rx * dx * s + ux * dy * s
  cam.ty = cam.ty + uy * dy * s
  cam.tz = cam.tz - rz * dx * s + uz * dy * s
  glv:update()
end

-- Drawing the view ----------------------------------------------------------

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

local function draw_axes(len, h)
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
  local th = mgf.text_height()
  for _, a in ipairs { { "X", len, 0, 0, 0xFF7070 }, { "Y", 0, len, 0, 0x70F080 },
                       { "Z", 0, 0, len, 0x70A8FF } } do
    local x, y, z = gl.Project(a[2] * 1.08, a[3] * 1.08, a[4] * 1.08)
    if x and z < 1 then glv:label_at(floor(x) + 3, floor(h - y) - th // 2, a[1], a[5]) end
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

glv:on_draw(function(v, w, h)
  local t0 = os.clock()
  v:clear_labels()
  gl.Viewport(0, 0, w, h)
  gl.ClearColor(0.07, 0.08, 0.1)
  gl.Clear(gl.COLOR_BUFFER_BIT + gl.DEPTH_BUFFER_BIT)
  background()
  if not model then
    local t = "Mesh Viewer: File > Open (O) to choose a model"
    v:label_at((w - mgf.text_width(t)) // 2, h // 2 - mgf.text_height(), t, 0xC8D0DC)
    return
  end

  local r = info.radius > 0 and info.radius or 1
  gl.MatrixMode(gl.PROJECTION)
  gl.LoadIdentity()
  -- the depth range around the model, wherever the view was moved
  local y, p = rad(cam.yaw), rad(cam.pitch)
  local ex = cam.tx - cam.dist * sin(y) * cos(p)
  local ey = cam.ty + cam.dist * sin(p)
  local ez = cam.tz + cam.dist * cos(y) * cos(p)
  local d = math.sqrt(ex * ex + ey * ey + ez * ez)
  gl.Perspective(FOV, w / h, max(d - r * 3, r * 0.002), d + r * 4)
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
  if view.axes then draw_axes(r * 0.7, h) end
  gl.PopMatrix()
  render_ms = floor((os.clock() - t0) * 1000 + 0.5)
  if not message then show_status() end
end)

-- Input in the view ----------------------------------------------------------

-- Closed from a timer, not at once: Esc comes from the view's own input
-- handler, and closing the window there would free the view while MGF is
-- still delivering its event.
local function quit()
  mgf.timer(0, function() if win:alive() then win:close() end end)
end

-- Keys the menus cannot name (punctuation), and the arrows; the rest go on
-- to the menus' shortcuts.
local VIEW_KEYS = {
  ["+"] = function() zoom(1 / 1.15) end, ["="] = function() zoom(1 / 1.15) end,
  ["-"] = function() zoom(1.15) end,
  [","] = function() step_frame(-1) end, ["."] = function() step_frame(1) end,
  ["["] = function() speed(-2) end, ["]"] = function() speed(2) end,
}
local VIEW_SCANCODES = {
  [0x4B] = function() orbit(-10, 0) end, [0x4D] = function() orbit(10, 0) end,
  [0x48] = function() orbit(0, -8) end, [0x50] = function() orbit(0, 8) end,
  [0x47] = fit, [0x01] = quit,                      -- Home: reset; Esc: quit
}

glv:on_input(function(v, e)
  if e.type == "press" then
    if not model then return true end
    local move = e.button ~= 1 or e.shift
    drag = { kind = move and "move" or "turn", x = e.x, y = e.y }
    return true
  elseif e.type == "move" then
    if drag and (e.left or e.right or e.middle) then
      local dx, dy = e.x - drag.x, e.y - drag.y
      drag.x, drag.y = e.x, e.y
      if drag.kind == "move" then pan(dx, dy) else orbit(dx * 0.4, dy * 0.4) end
      return true
    end
  elseif e.type == "release" then
    if not (e.left or e.right or e.middle) then drag = nil end
    return true
  elseif e.type == "wheel" then
    zoom(1.12 ^ e.wheel)
    return true
  elseif e.type == "key" and e.pressed then
    local f = VIEW_SCANCODES[e.scancode]
    if f and (e.extended or e.scancode == 0x01) then f(); return true end
    f = e.char and not e.ctrl and not e.alt and VIEW_KEYS[e.char]
    if f then f(); return true end
  elseif e.type == "focus_out" then
    drag = nil
  end
  return false                        -- to the window: the menus' shortcuts
end)

-- The menus' items ------------------------------------------------------------

file_menu:add("&Open...", "O", open_dialog)
file_menu:add("&Reload", "F5", reload)
file_menu:add("Choose &skin...", "K", skin_dialog)
file_menu:add("Save the view as &PNG...", "P", save_png)
file_menu:add_separator()
file_menu:add("&Quit", "Ctrl+Q", quit)

mode_items.solid = view_menu:add("&Solid", nil, function() set_mode("solid") end,
                                 { checkable = true, checked = true })
mode_items.wire = view_menu:add("&Wireframe", nil, function() set_mode("wire") end,
                                { checkable = true })
mode_items.both = view_menu:add("Solid an&d wireframe", nil, function() set_mode("both") end,
                                { checkable = true })
view_menu:add("Ne&xt drawing mode", "W", cycle_mode)
view_menu:add_separator()
for _, c in ipairs(CHECKS) do
  local key = c[1]
  items[key] = view_menu:add(c[2], c[3], function(_, on)
    set_view(key, on)
    if key == "turn" then update_timer() end
  end, { checkable = true, checked = view[key] })
end
view_menu:add_separator()
items.panel = view_menu:add("&Info panel", "I", function(_, on) set_view("panel", on) end,
                            { checkable = true, checked = true })
view_menu:add("&Reset the view", "R", fit)

anim_menu:add("&Play / pause", "Space", play_pause)
anim_menu:add("P&revious animation", "PgUp", function() set_anim(anim.index - 1) end)
anim_menu:add("&Next animation", "PgDn", function() set_anim(anim.index + 1) end)
anim_menu:add("Frame &back   ,", nil, function() step_frame(-1) end)
anim_menu:add("Frame &on   .", nil, function() step_frame(1) end)
anim_menu:add("&Slower   [", nil, function() speed(-2) end)
anim_menu:add("&Faster   ]", nil, function() speed(2) end)

local KEYS_HELP = [[
In the view:
  Left drag: turn it.  Right or middle drag, Shift+left: move it.
  Wheel, + and -: zoom.  Arrows: turn.  Home or R: reset.

O open a model, K choose a skin, F5 reload, P save the view as PNG
W solid, wireframe, both;  T L S N: texture, light, smooth, normals
G A Z: grid, axes, the model stands on Z;  U turn it round
Space play or pause;  PgUp PgDn the animation before / after
, and . a frame back / on;  [ and ] slower / faster
I the panel;  F1 these keys;  Esc or Ctrl+Q quit]]

help_menu:add("&Keys", "F1", function() mgf.message(win, "info", "ok", KEYS_HELP) end)
help_menu:add("&About", nil, function()
  mgf.message(win, "info", "ok", "Mesh Viewer\n\nMD2, OBJ and FBX models, drawn with " ..
    "LeptOS's OpenGL 1.1, in a window of MGF widgets.\nThe viewer is a Lua script; " ..
    "formats: " .. mesh.formats .. ".")
end)

bar:add("&File", file_menu)
bar:add("&View", view_menu)
bar:add("&Animation", anim_menu)
bar:add("&Help", help_menu)

-- The panel's controls ----------------------------------------------------------

for _, c in ipairs(CHECKS) do
  local key = c[1]
  checks[key]:on("changed", function(w)
    if syncing then return end
    set_view(key, w:checked())
    if key == "turn" then update_timer() end
  end)
end
mode_combo:set_value(1)
mode_combo:on("changed", function(w)
  if not syncing and w:value() then set_mode(MODES[w:value()]) end
end)
anim_combo:on("changed", function(w)
  if not syncing and w:value() then set_anim(w:value()) end
end)
prev_button:on("clicked", function() set_anim(anim.index - 1) end)
next_button:on("clicked", function() set_anim(anim.index + 1) end)
play_button:on("clicked", play_pause)
frame_slider:on("changed", function(w)
  if syncing or not animated() then return end
  anim.playing = false
  anim.pos = w:value()
  show_anim()
  update_timer()
  glv:update()
end)
fps_spin:on("changed", function(w)
  if not syncing then anim.fps = w:value() end
end)

-- Start ---------------------------------------------------------------------

anim_box:set_visible(false)
show_status()
glv:focus()
for _, path in ipairs { ... } do
  if open_model(path) then break end
end
mgf.run()
if model then model:close() end
