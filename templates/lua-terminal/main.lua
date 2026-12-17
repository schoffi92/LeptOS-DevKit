-- myapp: a terminal app for LeptOS in Lua, made from the devkit's
-- lua-terminal template. It runs in a Terminal window ("terminal": true
-- in manifest.json) and reads every key as it is pressed (the term
-- module, devkit lua/lua_api.md).

local term = require "term"

local function clear() io.write("\27[2J\27[H") end

local cols, rows = term.size()
local x, y = cols // 2, rows // 2

local function draw()
  clear()
  io.write("My App -- arrows move the star, q quits\n")
  io.write(string.format("\27[%d;%dH*", y, x))
  io.flush()
end

assert(term.raw())
draw()
while true do
  local k = term.readkey()
  if not k or k == "q" or k == "escape" then break end
  if k == "up" and y > 2 then y = y - 1
  elseif k == "down" and y < rows then y = y + 1
  elseif k == "left" and x > 1 then x = x - 1
  elseif k == "right" and x < cols then x = x + 1
  end
  draw()
end
term.restore()
clear()
