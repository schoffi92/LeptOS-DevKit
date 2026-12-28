-- Chess Teacher: five openings and five endings to learn, reviews of what
-- you got wrong, and a computer opponent (README.md).
--
--   src/chess.lua        the rules, FEN and SAN
--   src/engine.lua       the opponent: csrc/chesscore.c, or engine_lua.lua
--   src/endgame.lua      perfect play in small endings (assets/endings.bin)
--   src/lessons.lua      the lessons, one file each in src/lessons/
--   src/trainer.lua      practising, testing, reviewing (no drawing)
--   src/freegame.lua     a free game, and the mistakes in it
--   src/store.lua        progress: SQLite if it is installed, else a file
--   src/ui.lua, board.lua, screens.lua    what is on the window

local app = require "app"
local gfx = require "gfx"
local endgame = require "endgame"
local lessons = require "lessons"
local store = require "store"
local trainer = require "trainer"
local ui = require "ui"
local _ = app.tr

lessons.load(_)
trainer.translate(_)
endgame.load(app.asset("assets/endings.bin"))

local raw, trouble = store.open(app.data_dir())
local progress = store.guard(raw)
local screens = require "screens"

local w = assert(gfx.open(screens.W, screens.H, app.title))
ui.setup(w)
screens.setup(progress)

function app.on_draw(win) screens.draw(win) end
function app.on_key(e) return screens.key(e) end
function app.on_mouse(e) return ui.mouse(e) end
function app.on_look(e) ui.look(e.theme) end
function app.on_quit()
    screens.leave()
    progress:save()
    progress:close()
end

screens.home()
if trouble == "damaged" then
    gfx.warning(_("The file with your progress was damaged. It is kept beside a new one, as progress.lua.damaged."))
elseif trouble then
    gfx.warning(_("The progress database cannot be used, so a file is used instead: %s"):format(trouble))
end
w:focus()
app.run(w)
w:close()
