-- myapp: a Lua app for LeptOS in parts, made from the devkit's lua-app
-- template (devkit lua/lua-apps.md):
--
--   main.lua             this: the window, on require "app"'s loop
--   src/tally.lua        what the app knows, without a window:
--                        require "tally" finds it (src/ is on the path)
--   tests/tally_test.lua its unit tests: make test
--
-- The count is kept between runs, in ~/.config/myapp/config.lua.

local app = require "app"
local gfx = require "gfx"
local tally = require "tally"
local _ = app.tr                    -- the user's language (locale/, see the Makefile)

local W, H = 320, 200
local button = { x = 100, y = 110, w = 120, h = 40 }
local t = tally.new(app.load_config({ count = 0, best = 0 }))

local function inside(b, x, y)
    return x >= b.x and x < b.x + b.w and y >= b.y and y < b.y + b.h
end

function app.on_draw(w)
    w:fill(0, 0, W, H, 0x1E2430)
    w:text(20, 20, app.title, 0xFFD060, 3)
    w:text(20, 60, _("Count: %d"):format(t.count), 0xFFFFFF, 2)
    w:text(20, 84, _("Best: %d"):format(t.best), 0xA0B0C0, 1)
    w:fill(button.x, button.y, button.w, button.h, 0x3A6EA5)
    local label = _("Click me")
    w:text(button.x + (button.w - w:textwidth(label, 2)) // 2, button.y + 12, label, 0xFFFFFF, 2)
    w:text(20, H - 24, _("Space: +1   R: reset   Esc: quit"), 0x8090A0, 1)
end

function app.on_mouse(e)
    if e.kind == "press" and e.left and inside(button, e.x, e.y) then
        t:add()
    else
        return false                -- nothing changed: no need to draw
    end
end

function app.on_key(e)
    if not e.pressed then return false end
    if e.scancode == 0x01 then      -- Esc
        app.quit()
    elseif e.char == " " then
        t:add()
    elseif e.char == "r" or e.char == "R" then
        t:reset()
    else
        return false
    end
end

function app.on_quit()
    app.save_config(t:save())
end

local w = assert(gfx.open(W, H, app.title))
w:focus()
app.run(w)
w:close()
