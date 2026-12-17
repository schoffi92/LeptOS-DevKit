-- myapp: a window app for LeptOS in Lua, made from the devkit's
-- lua-window template: a button to click, a count, and the keyboard.
-- The shape of every gfx script: open a window, draw, show, then wait
-- for events and draw again (devkit lua/lua_api.md).

local gfx = require "gfx"
local sys = require "sys"
-- The text in the user's language: _("...") looks it up in the pack's
-- translations (locale/<lang>.po, see the Makefile), else stays English.
local _, ngettext = sys.gettext("myapp")

local W, H = 320, 200
local w = assert(gfx.open(W, H, _("My App")))
w:focus()

local count = 0
local button = { x = 100, y = 110, w = 120, h = 40 }

local function draw()
  w:fill(0, 0, W, H, 0x1E2430)
  w:text(20, 20, _("My App"), 0xFFD060, 3)
  w:text(20, 64, ngettext("Clicked %d time", "Clicked %d times", count):format(count), 0xFFFFFF, 2)
  w:fill(button.x, button.y, button.w, button.h, 0x3A6EA5)
  local label = _("Click me")
  w:text(button.x + (button.w - w:textwidth(label, 2)) // 2, button.y + 12, label, 0xFFFFFF, 2)
  w:text(20, H - 24, _("Space: +1   R: reset   Esc: quit"), 0x8090A0, 1)
  w:show()
end

local function inside(b, x, y)
  return x >= b.x and x < b.x + b.w and y >= b.y and y < b.y + b.h
end

draw()
while true do
  local e = w:wait()
  if e.type == "close" then
    break
  elseif e.type == "mouse" and e.kind == "press" and e.left and inside(button, e.x, e.y) then
    count = count + 1
    draw()
  elseif e.type == "key" and e.pressed then
    if e.scancode == 0x01 then break end          -- Esc
    if e.char == " " then
      count = count + 1
    elseif e.char == "r" or e.char == "R" then
      count = 0
    end
    draw()
  end
end
w:close()
