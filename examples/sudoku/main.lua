-- sudoku: Sudoku for LeptOS, in Lua. A new puzzle every time, in a mini
-- size (6 x 6) and three levels, with notes, hints that say why, a
-- scoreboard, statistics and achievements.
--
-- Here: the window, the keys, the mouse and the game pad, what the buttons
-- do, and what is kept. The rest is in src/:
--   grid     the rules and the solver       round    one puzzle being played
--   logic    solving step by step           scores   points and scoreboard
--   maker    new puzzles                    goals    which achievements
--   screens  what each screen looks like    view     drawing
--   sounds   the notes                      words    translations
local gfx = require "gfx"
local app = require "app"
local grid = require "grid"
local maker = require "maker"
local round = require "round"
local scores = require "scores"
local goals = require "goals"
local screens = require "screens"
local sounds = require "sounds"
local view = require "view"
local words = require "words"
local _ = words[1]

-- LeptOS's record of the player (achievements, stats, saves). applaunch says
-- which game this is; started from a terminal, the name does. nil if the
-- pack is not installed: the game then plays the same without achievements.
local game
do
  local ok, m = pcall(require, "game")
  if ok and (m.init() or m.init("sudoku")) then game = m end
end

local g = {                             -- everything the screens show
  screen = "menu", level = "easy", cell = 41, flash = {}, scraps = {}, noting = false, name = "",
  settings = app.load_config { theme = "auto", sound = true, marks = true, highlight = true, tidy = true, clock = true,
                               name = "", level = "easy" },
  dir = app.dir,
}

-- ---- Kept between games ------------------------------------------------------

local folder = game and game.save_dir() or app.data_dir()

local function read(name)
  local f = folder and io.open(folder .. "/" .. name, "r")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end

-- To a new file, renamed over the old one: a crash leaves one of the two.
local function write(name, text)
  if not folder then return end
  local path = folder .. "/" .. name
  local f = io.open(path .. ".new", "w")
  if not f then return end
  local ok = f:write(text)
  ok = f:close() and ok
  if ok then os.rename(path .. ".new", path) else os.remove(path .. ".new") end
end

local numbers = {}                      -- instead of libgame's stats
if not game then
  for k, x in (read "stats.txt" or ""):gmatch("([%l_]+) (%d+)\n") do numbers[k] = #x < 15 and tonumber(x) or nil end
end
g.store = { stat = function(n) return game and game.stat(n) or numbers[n] or 0 end }
function g.store.set(n, x)
  if game then return game.set_stat(n, x) end
  numbers[n] = x
  local out = {}
  for k, v in pairs(numbers) do out[#out + 1] = k .. " " .. v .. "\n" end
  table.sort(out)
  write("stats.txt", table.concat(out))
end
function g.store.add(n, x)
  x = g.store.stat(n) + (x or 1)
  g.store.set(n, x)
  return x
end

local function today()                  -- a number for each day, by the local clock
  local t = os.date("*t")
  return os.time { year = t.year, month = t.month, day = t.day, hour = 12 } // 86400
end

function g.days()                       -- in a row, up to today or yesterday
  return g.store.stat("last_day") >= today() - 1 and g.store.stat("days") or 0
end

g.board = scores.load(read "scores.txt")
g.saved = round.load(read "puzzle.txt")

local function keep()                   -- the puzzle being played
  if g.round and not g.round.done then
    write("puzzle.txt", g.round:save())
    g.saved = g.round
  end
end

local function forget()
  if folder then os.remove(folder .. "/puzzle.txt") end
  g.saved = nil
end

-- ---- The window ---------------------------------------------------------------

local w = assert(gfx.open(760, 560, "Sudoku", { resizable = true }))
view.use(w)
view.theme(g.settings.theme)
sounds.on = g.settings.sound
w:focus()

view.focus = 1
local dirty, running, maker_run = true, true, nil
local now = gfx.clock()

local function go(screen)
  g.screen, view.focus, dirty = screen, 1, true
end

local function draw()
  g.w, g.h = w:size()
  screens[g.screen](g, now)
  if g.scraps[1] then screens.confetti(g) end
  w:show()
  dirty = false
end

-- ---- Playing ------------------------------------------------------------------

local pad_id                            -- the pad in use
local by_pad = false                    -- the last input came from it

local function rumble(strong, weak, ms)
  if pad_id and by_pad then pcall(gfx.rumble, pad_id, strong, weak, ms) end
end

local function start(level)             -- a coroutine makes it, while the window lives on
  g.level, g.settings.level = level, level
  maker_run = coroutine.create(function() return maker.make(level, math.random, coroutine.yield) end)
  go "making"
end

local next_empty

local function play(r)
  g.round, g.hint, g.message, g.flash, g.scraps, g.digit = r, nil, nil, {}, {}, nil
  g.level = r.level
  g.cell = r.g.n == 9 and 41 or 15      -- near the middle, but one to be filled
  if r.v[g.cell] ~= 0 then next_empty() end
  go "play"
end

local function make_more()              -- 12 ms of work on the new puzzle
  local stop = gfx.clock() + 12
  repeat
    local ok, v, solution = coroutine.resume(maker_run)
    if not ok then error(v) end
    if coroutine.status(maker_run) == "dead" then
      maker_run = nil
      g.store.add("started_" .. g.level)
      play(round.new(g.level, v, solution, g.settings.marks))
      keep()
      return
    end
  until gfx.clock() >= stop
end

local function throw_scraps()
  local k = { 0xE8534F, 0xF2B134, 0x4FB06D, 0x3F82E6, 0x9B5DE5 }
  for i = 1, 90 do
    g.scraps[i] = { x = math.random(0, g.w), y = -math.random(0, g.h), w = math.random(5, 9), h = math.random(5, 11),
                    vx = math.random(-30, 30), vy = math.random(120, 260), color = k[math.random(#k)] }
  end
end

local function solved()
  local r, st = g.round, g.store
  local res = { from = now }
  g.result, g.naming, g.fresh = res, false, nil
  r.time = math.floor(r.time)
  if r:counts() then
    local day, l = today(), r.level
    local days = goals.streak(day, st.stat("last_day"), st.stat("days"))
    st.set("last_day", day)
    st.set("days", days)
    if days > st.stat("most_days") then st.set("most_days", days) end
    local all = st.add("solved")
    st.add("solved_" .. l)
    st.add("time_" .. l, r.time)
    if r.mistakes == 0 and r.hints == 0 then st.add("clean_" .. l) end
    local best = st.stat("best_" .. l)
    if best == 0 or r.time < best then
      res.best = true
      st.set("best_" .. l, math.max(1, r.time))
    end
    res.points = scores.points(l, r.time, r.mistakes, r.hints)
    g.fresh = { points = res.points, time = r.time, mistakes = r.mistakes, hints = r.hints, date = os.time(), name = g.settings.name }
    res.place = scores.add(g.board, l, g.fresh)
    if res.place then
      g.name, g.naming = g.settings.name, not by_pad
      write("scores.txt", scores.save(g.board))
    end
    if game then
      for _i, e in ipairs(goals.earned(r, { solved = all, days = days, board = #g.board[l], hour = os.date("*t").hour })) do
        if e[2] then game.progress(e[1], e[2]) else game.unlock(e[1]) end
      end
    end
  end
  forget()
  g.flash = {}
  for c = 1, r.g.cells do g.flash[c] = now + (r.g.row[c] + r.g.col[c]) * 45 end
  throw_scraps()
  sounds.play "won"
  rumble(0.6, 0.8, 500)
  go "won"
end

local function name_done()              -- the name typed goes to the scoreboard
  if not g.naming then return end
  g.naming, dirty = false, true
  g.name = scores.name(g.name)
  g.settings.name, g.fresh.name = g.name, g.name
  write("scores.txt", scores.save(g.board))
  app.save_config(g.settings)
end

local function changed(out, sound)      -- after something was written into the grid
  if not out then return end
  local r = g.round
  if not by_pad then r.pad_only = false end
  g.hint, g.message, dirty = nil, nil, true
  if out.done then return solved() end
  if out.wrong then
    sounds.play "wrong"
    rumble(0.7, 0.2, 180)
  elseif out.units[1] then
    for _i, u in ipairs(out.units) do
      for i, c in ipairs(r.g.units[u]) do g.flash[c] = now + i * 35 end
    end
    sounds.play "unit"
  else
    sounds.play(sound)
  end
  if out.full then g.message = _("The grid is full, but something in it is wrong.") end
  keep()
end

local function digit(d, note)
  local r = g.round
  if d > r.g.n then return end
  g.digit, dirty = d, true
  if note ~= g.noting then
    changed(r:note(g.cell, d), "note")
  else
    changed(r:put(g.cell, d, g.settings.tidy), "put")
  end
end

local function move(dx, dy)
  local n = g.round.g.n
  local c = g.cell - 1
  g.cell = (c // n + dy) % n * n + (c % n + dx) % n + 1
  g.hint, dirty = nil, true
end

function next_empty(back)
  local cells = g.round.g.cells
  for i = 1, cells do
    local c = (g.cell - 1 + (back and -i or i)) % cells + 1
    if g.round.v[c] == 0 then g.cell, g.hint, dirty = c, nil, true return end
  end
end

-- What the buttons do; the keys and the pad call these as well.
local acts = {}
local function act(name, arg) return acts[name](arg) end

function acts.quit() running = false end
function acts.menu() name_done() go "menu" end
function acts.back()
  if g.screen == "play" or g.screen == "paused" then keep() end
  name_done()
  if g.screen == "menu" then return acts.quit() end
  if g.screen == "making" then maker_run = nil end
  go "menu"
end
acts["continue"] = function() if g.saved then play(g.saved) end end
function acts.new(level)
  g.wanted = level
  if g.saved then go "confirm" view.focus = 2 else start(level) end
end
function acts.make(level)
  name_done()
  start(level)
end
function acts.pause() keep() go "paused" end
function acts.resume() go "play" end
function acts.scores(level)
  name_done()
  if g.screen ~= "scores" and not level then g.level = g.settings.level end
  local focus = view.focus
  g.level = level or g.level
  local same = g.screen == "scores"
  go "scores"
  if same then view.focus = focus else
    for i, l in ipairs(screens.levels) do if l == g.level then view.focus = i end end
  end
end
function acts.achievements()
  g.goals = game and game.achievements()
  go "achievements"
end
function acts.stats() go "stats" end
function acts.settings() go "settings" end
function acts.help() go "help" end
function acts.name() g.naming, dirty = true, true end

function acts.set(what)
  local s = g.settings
  if what == "theme" then
    local at = 1
    for i, t in ipairs(view.themes) do if t == s.theme then at = i end end
    s.theme = view.themes[at % #view.themes + 1]
    view.theme(s.theme)
  else
    s[what] = not s[what]
    sounds.on = s.sound
    if what == "sound" then sounds.play "unit" end
  end
  app.save_config(s)
  dirty = true
end

function acts.digit(d) digit(d) end
function acts.notes() g.noting, dirty = not g.noting, true end
function acts.all_notes() changed(g.round:note_all(), "note") end
function acts.erase() changed(g.round:erase(g.cell), "erase") end
function acts.undo() if g.round:undo() then changed({ units = {} }, "erase") end end
function acts.redo() if g.round:redo() then changed({ units = {} }, "put") end end
function acts.hint()                    -- first what and why, then the digit
  local r = g.round
  if g.hint then return changed(r:take(g.hint, g.settings.tidy), "put") end
  local h = r:hint()
  if not h then                         -- (every puzzle made here can be reasoned out)
    for c = 1, r.g.cells do
      if r.v[c] == 0 then h = { cell = c, digit = r.solution[c], kind = "look" } break end
    end
  end
  if not h then return end
  if not by_pad then r.pad_only = false end
  g.hint, g.cell, g.digit, g.message, dirty = h, h.cell, h.digit, nil, true
  sounds.play "hint"
  keep()
end

-- ---- Input --------------------------------------------------------------------

-- The digit of a key, whatever the keyboard's layout: the row above the
-- letters, or the number block (0x52 and 0x53 there are 0 and the comma).
local row = {}
for d = 0, 9 do row[d == 0 and 0x0B or d + 1] = d end
local block = { [0x4F] = 1, [0x50] = 2, [0x51] = 3, [0x4B] = 4, [0x4C] = 5, [0x4D] = 6, [0x47] = 7, [0x48] = 8, [0x49] = 9, [0x52] = 0 }

local letters = { n = "notes", a = "all_notes", z = "undo", u = "undo", y = "redo", r = "redo", h = "hint", p = "pause" }

local function step_focus(by)
  if view.list and view.list > 0 then
    view.focus, dirty = ((view.focus or 1) - 1 + by) % view.list + 1, true
  end
end

local function press_focus()
  for _i, b in ipairs(view.hot) do
    if b.list == view.focus and not b.off then return act(b.action, b.arg) end
  end
end

local arrows = { [0x48] = { 0, -1 }, [0x50] = { 0, 1 }, [0x4B] = { -1, 0 }, [0x4D] = { 1, 0 } }

local function on_key(e)
  if not e.pressed then return end
  by_pad = false
  local code, char = e.scancode, e.char
  local arrow = e.extended and arrows[code]
  local enter = code == 0x1C
  if g.screen == "play" then
    local d = row[code] or not e.extended and block[code]
    if arrow then return move(arrow[1], arrow[2]) end
    if code == 0x01 then return acts.back() end
    if d and d > 0 and not e.ctrl and not e.alt then return digit(d, e.shift) end
    if d == 0 or code == 0x0E or (e.extended and code == 0x53) then return acts.erase() end
    if code == 0x0F then return next_empty(e.shift) end
    if (enter or code == 0x39) and g.hint then return acts.hint() end
    local a = char and letters[char:lower()]
    -- Ctrl+Z, Ctrl+Y: the character may be a control one
    if e.ctrl and char == "\26" then a = "undo" elseif e.ctrl and char == "\25" then a = "redo" end
    if a then act(a) end
    return
  end
  if g.naming then
    if enter then return name_done() end
    if code == 0x01 then return acts.back() end
    if code == 0x0E then
      local cut = utf8.offset(g.name, -1)
      g.name, dirty = g.name ~= "" and cut and g.name:sub(1, cut - 1) or "", true
    elseif char and not e.ctrl and not e.alt and not char:find("%c") and (utf8.len(g.name) or 0) < scores.NAME then
      g.name, dirty = g.name .. char, true
    end
    return
  end
  if code == 0x01 then
    if g.screen == "paused" then return acts.resume() end
    return acts.back()
  end
  if g.screen == "paused" and char and char:lower() == "p" then return acts.resume() end
  if arrow then return step_focus(arrow[1] + arrow[2]) end
  if code == 0x0F then return step_focus(e.shift and -1 or 1) end
  if enter or code == 0x39 then return press_focus() end
end

local function on_mouse(e)
  local b = view.at(e.x, e.y)
  if e.kind == "move" then
    if b and b.list and view.focus ~= b.list and not (e.left or e.right) then view.focus, dirty = b.list, true end
    return
  end
  if e.kind ~= "press" then return end
  by_pad = false
  if not b or b.off then return end
  if b.action ~= "board" then
    if e.left then act(b.action, b.arg) end
    return
  end
  if g.screen ~= "play" then return end
  local c = screens.cell_at(g.layout, g.round.g.n, e.x, e.y)
  if not c then return end
  if c ~= g.cell then g.hint = nil end
  g.cell, dirty = c, true
  if e.right and g.digit then changed(g.round:note(c, g.digit), "note") end
end

-- The pad: buttons act when they go down, directions again while held.
local held, again, next_look = {}, {}, 0
local function on_pad()
  if not pad_id then
    if now < next_look then return end
    next_look = now + 1000
    local ok, list = pcall(gfx.pads)
    for _i, p in ipairs(ok and list or {}) do
      if p.standard and not pad_id then pad_id = p.id end
    end
    if not pad_id then return end
  end
  local p = gfx.pad(pad_id)
  if not p then pad_id, held = nil, {} return end
  local down = { a = p.a, b = p.b, x = p.x, y = p.y, lb = p.lb, rb = p.rb, start = p.start, back = p.back,
    left = p.left or (p.lx or 0) < -0.6, right = p.right or (p.lx or 0) > 0.6,
    up = p.up or (p.ly or 0) < -0.6, down = p.down or (p.ly or 0) > 0.6 }
  local hit = {}
  for k, v in pairs(down) do
    if v and not held[k] then
      hit[k], again[k] = true, now + 350
    elseif v and now >= again[k] and (k == "left" or k == "right" or k == "up" or k == "down" or k == "lb" or k == "rb") then
      hit[k], again[k] = true, now + 90
    end
  end
  held = down
  if not next(hit) then return end
  by_pad = true
  local dx = (hit.right and 1 or 0) - (hit.left and 1 or 0)
  local dy = (hit.down and 1 or 0) - (hit.up and 1 or 0)
  if g.screen == "play" then
    if dx ~= 0 or dy ~= 0 then move(dx, dy) end
    local n = g.round.g.n
    if hit.lb or hit.rb then g.digit, dirty = ((g.digit or (hit.rb and n or 1)) - 1 + (hit.rb and 1 or -1)) % n + 1, true end
    if hit.a then
      if g.hint then acts.hint() elseif g.digit then digit(g.digit, g.noting) end
    elseif hit.x and g.digit then digit(g.digit, not g.noting)
    elseif hit.b then acts.erase()
    elseif hit.y then acts.hint()
    elseif hit.back then acts.undo()
    elseif hit.start then acts.pause() end
    return
  end
  if dx + dy ~= 0 then step_focus(dx + dy) end
  if hit.start and g.screen == "paused" then return acts.resume() end
  if hit.a or hit.start then
    name_done()
    return press_focus()
  end
  if hit.b then acts.back() end
end

-- ---- The loop -----------------------------------------------------------------

local function moving()                 -- is something on the screen moving?
  if g.screen == "making" or g.scraps[1] then return true end
  if g.screen == "play" or g.screen == "won" then
    for _i, t in pairs(g.flash) do if now < t + 520 then return true end end
  end
  return false
end

local last, second, blink = now, 0, 0
local was_moving = false
while running do
  local wait = (moving() or pad_id or sounds.busy()) and 30 or 200
  local e = w:wait(dirty and 1 or wait)
  now = gfx.clock()
  if e.type == "close" then
    break
  elseif e.type == "key" then
    on_key(e)
  elseif e.type == "mouse" then
    on_mouse(e)
  elseif e.type == "focus" then
    if not e.focused and g.screen == "play" then acts.pause() end
    dirty = true
  elseif e.type == "resize" then
    dirty = true
  elseif e.type == "look" then
    view.theme(g.settings.theme)
    dirty = true
  end
  on_pad()
  if maker_run then make_more() end
  sounds.feed()

  local dt = math.min(1, (now - last) / 1000)
  last = now
  if g.screen == "play" then
    g.round.time = g.round.time + dt
    if g.round.time // 1 ~= second then second, dirty = g.round.time // 1, true end
    if second % 15 == 0 and dirty and g.kept ~= second then g.kept = second keep() end
  elseif g.screen == "won" and now // 500 ~= blink then
    blink, dirty = now // 500, true
  end
  if g.scraps[1] then
    for i = #g.scraps, 1, -1 do
      local p = g.scraps[i]
      p.x, p.y = p.x + p.vx * dt, p.y + p.vy * dt
      if p.y > g.h or g.screen ~= "won" then table.remove(g.scraps, i) end
    end
    dirty = true
  end
  local m = moving()
  if m or was_moving then dirty = true end
  was_moving = m
  if dirty then draw() end
end

if g.screen == "play" or g.screen == "paused" then keep() end
name_done()
app.save_config(g.settings)
sounds.stop()
w:close()
