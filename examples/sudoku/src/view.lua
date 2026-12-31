-- view: drawing: the colours, the fonts (made for the size needed), text
-- that fits, and buttons, which note where they are for the mouse.
local gfx = require "gfx"

local view = { hot = {} }

local FONTS = "/usr/share/font/DejaVuSans"
local win, fonts = nil, {}

view.themes = { "auto", "light", "dark", "paper" }
local palettes = {
  light = { back = 0xE9EEF5, card = 0xFFFFFF, board = 0xFFFFFF, line = 0xC3CCD9, thick = 0x34435A, given = 0x1E2A3C,
    mine = 0x1F62C8, wrong = 0xD02B2B, wrong_back = 0xFBDADA, chosen = 0xA9CCF7, peer = 0xEBF2FB, same = 0xCBE0FA,
    note = 0x5E6E86, hinted = 0x1C8A55, hint = 0xFFE9A6, text = 0x1E2A3C, dim = 0x66758C, accent = 0x2A6FDB,
    accent_text = 0xFFFFFF, button = 0xD8E1ED, flash = 0x9BE3B5, gold = 0xB57A00 },
  dark = { back = 0x171C26, card = 0x222A38, board = 0x202735, line = 0x3A465A, thick = 0x8FA0BA, given = 0xE8EDF6,
    mine = 0x74B0FF, wrong = 0xFF7B7B, wrong_back = 0x5A2630, chosen = 0x35588C, peer = 0x283246, same = 0x2F4568,
    note = 0x9AA9C0, hinted = 0x6FD9A0, hint = 0x5E5020, text = 0xE8EDF6, dim = 0x93A1B8, accent = 0x3F82E6,
    accent_text = 0xFFFFFF, button = 0x313C50, flash = 0x2E7A50, gold = 0xF2C14E },
  paper = { back = 0xEFE6D2, card = 0xFAF4E6, board = 0xFBF6EA, line = 0xCDBF9F, thick = 0x4B3B26, given = 0x33271A,
    mine = 0x8A4B14, wrong = 0xB3261E, wrong_back = 0xF3D3C4, chosen = 0xEBCF94, peer = 0xF4EAD2, same = 0xF0DDB2,
    note = 0x7D6A4C, hinted = 0x4C7A2C, hint = 0xF7E08C, text = 0x33271A, dim = 0x7D6A4C, accent = 0x9A5A1E,
    accent_text = 0xFFFFFF, button = 0xE2D5B8, flash = 0xC5DB9C, gold = 0xA06A00 },
}

-- "auto" is light or dark, as the user's own windows are.
function view.theme(name)
  if not palettes[name] then
    local ok, t = pcall(gfx.theme)
    local c = ok and type(t) == "table" and t.window or 0xFFFFFF
    name = (c >> 16) + 2 * (c >> 8 & 255) + (c & 255) < 512 and "dark" or "light"
  end
  view.color = palettes[name]
end

function view.use(window) win = window end

function view.start()                   -- a new picture
  view.hot, view.list = {}, 0
  local w, h = win:size()
  win:fill(0, 0, w, h, view.color.back)
  return w, h
end

function view.fill(x, y, w, h, c)
  if w > 0 and h > 0 then win:fill(x // 1, y // 1, w // 1, h // 1, c) end
end

function view.frame(x, y, w, h, c, t)
  t = t or 1
  view.fill(x, y, w, t, c)
  view.fill(x, y + h - t, w, t, c)
  view.fill(x, y, t, h, c)
  view.fill(x + w - t, y, t, h, c)
end

-- Colour a moved towards b, t from 0 to 1.
function view.mix(a, b, t)
  t = math.max(0, math.min(1, t))
  local out = 0
  for s = 16, 0, -8 do
    local p, q = a >> s & 255, b >> s & 255
    out = out << 8 | (p + (q - p) * t) // 1 | 0
  end
  return out
end

-- A font of px pixels: { font =, height =, middle = (of the capitals, from
-- the top), scale = }; the built-in one if there is no other.
local function font(px, bold)
  local key = bold and -px or px
  local f = fonts[key]
  if not f then
    local ok, fo, height, ascent = pcall(gfx.loadfont, FONTS .. (bold and "-Bold" or "") .. ".ttf", px)
    if ok and fo then
      f = { font = fo, height = height, middle = ascent - px * 0.365, scale = 1 }
    else
      local s = math.max(1, (px + 2) // 9)
      f = { scale = s, height = 10 * s, middle = 4 * s }
    end
    fonts[key] = f
  end
  win:setfont(f.font)
  return f
end

function view.width(s, px, bold)
  local f = font(px, bold)
  return win:textwidth(s, f.scale)
end

-- The largest size up to px at which s is no wider than w.
function view.fit(s, w, px, bold)
  while px > 9 and view.width(s, px, bold) > w do px = px - 1 end
  return px
end

-- Text whose capitals are centred on the height y; align "left" (x is its
-- left end), "center" or "right".
function view.text(x, y, s, px, color, align, bold)
  local f = font(px, bold)
  if align == "center" then
    x = x - win:textwidth(s, f.scale) / 2
  elseif align == "right" then
    x = x - win:textwidth(s, f.scale)
  end
  win:text(x // 1 | 0, (y - f.middle + 0.5) // 1 | 0, s, color, f.scale)
end

-- Text in lines no wider than w, from the top y; the y below it.
function view.para(x, y, w, s, px, color, bold, dry)
  local step = (px * 1.35) // 1
  for part in (s .. "\n"):gmatch("(.-)\n") do
    local line = ""
    for word in part:gmatch("%S+") do
      local longer = line == "" and word or line .. " " .. word
      if line ~= "" and view.width(longer, px, bold) > w then
        if not dry then view.text(x, y + step / 2, line, px, color, "left", bold) end
        y, line = y + step, word
      else
        line = longer
      end
    end
    if line ~= "" and not dry then view.text(x, y + step / 2, line, px, color, "left", bold) end
    y = y + step
  end
  return y
end

-- A button. o: value (text at its right end), on (pressed in, or chosen),
-- off (does nothing), px, list (the arrow keys reach it: it gets the next
-- number, and is drawn chosen if that is view.focus), badge (small text in
-- its corner), left (text at the left end).
function view.button(x, y, w, h, text, action, arg, o)
  o = o or {}
  local k = view.color
  local back, ink = k.button, k.text
  if o.list then
    view.list = view.list + 1
    if view.list == view.focus then back, ink = k.accent, k.accent_text end
  end
  if o.on then back, ink = k.accent, k.accent_text end
  if o.off then ink = view.mix(k.button, k.dim, 0.55) end
  view.fill(x, y, w, h, back)
  view.frame(x, y, w, h, view.mix(back, k.thick, 0.35))
  local px = o.px or 15
  if o.value then
    local room = w - 34 - view.width(o.value, px)
    view.text(x + 12, y + h / 2, text, view.fit(text, room, px), ink)
    view.text(x + w - 12, y + h / 2, o.value, px, ink, "right", true)
  elseif o.left then
    view.text(x + 12, y + h / 2, text, view.fit(text, w - 24, px, o.bold), ink, "left", o.bold)
  else
    view.text(x + w / 2, y + h / 2, text, view.fit(text, w - 10, px, o.bold), ink, "center", o.bold)
  end
  if o.badge then view.text(x + w - 5, y + 10, o.badge, 11, ink, "right") end
  view.hot[#view.hot + 1] = { x = x, y = y, w = w, h = h, action = action, arg = arg, off = o.off, list = o.list and view.list }
end

-- The place on the screen that does something at x, y.
function view.at(x, y)
  for i = #view.hot, 1, -1 do
    local b = view.hot[i]
    if x >= b.x and x < b.x + b.w and y >= b.y and y < b.y + b.h then return b end
  end
end

function view.spot(x, y, w, h, action, arg)     -- such a place without a picture
  view.hot[#view.hot + 1] = { x = x, y = y, w = w, h = h, action = action, arg = arg }
end

local images = {}
function view.image(path, x, y, size)           -- true if it could be drawn
  local key = path .. "@" .. size
  if images[key] == nil then
    images[key] = false
    local f = io.open(path, "rb")
    if f then
      local img = gfx.loadimage(f:read("a"))
      f:close()
      if img then images[key] = img:scale(size, size) or false end
    end
  end
  if images[key] then win:blit(images[key], x // 1 | 0, y // 1 | 0) end
  return images[key] and true
end

return view
