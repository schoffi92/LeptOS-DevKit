-- myapp: a Lua app with a module of its own in C, made from the devkit's
-- lua-cmodule template (devkit lua/lua-apps.md):
--
--   main.lua             this: the window
--   csrc/fast.c          require "fast", in C: make builds lib/lua/fast.so
--   tests/fast_test.lua  its tests: make test, or on LeptOS lua --test /apps/myapp

local app = require "app"
local gfx = require "gfx"
local fast = require "fast"
local _ = app.tr

local W, H = 360, 160
local numbers = {}
for i = 1, 100 do numbers[i] = i end

function app.on_draw(w)
    w:fill(0, 0, W, H, 0x1E2430)
    w:text(20, 20, app.title, 0xFFD060, 3)
    w:text(20, 70, _("1 + 2 + ... + 100 = %d"):format(fast.sum(numbers)), 0xFFFFFF, 2)
    w:text(20, 100, _("(added up in C, by lib/lua/fast.so)"), 0xA0B0C0, 1)
    w:text(20, H - 24, _("Esc: quit"), 0x8090A0, 1)
end

function app.on_key(e)
    if e.pressed and e.scancode == 0x01 then app.quit() end
    return false
end

local w = assert(gfx.open(W, H, app.title))
w:focus()
app.run(w)
w:close()
