-- screens: what each screen looks like. Each function draws from g, the
-- state main.lua keeps, and changes nothing in it. Buttons carry an action,
-- which main.lua's `act` does.
local grid = require "grid"
local round = require "round"
local scores = require "scores"
local view = require "view"
local words = require "words"
local _, ngettext = words[1], words[2]

local screens = {}

screens.levels = { "mini", "easy", "medium", "hard" }
screens.level = { mini = _("Mini 6x6"), easy = _("Easy"), medium = _("Medium"), hard = _("Hard") }

local function clock(t)
  t = t // 1 | 0
  if t >= 3600 then return ("%d:%02d:%02d"):format(t // 3600, t // 60 % 60, t % 60) end
  return ("%d:%02d"):format(t // 60, t % 60)
end
screens.clock = clock

local function title(w, text)
  view.text(w / 2, 34, text, view.fit(text, w - 40, 28, true), view.color.text, "center", true)
end

local function back(w, h, text)
  view.button((w - 200) // 2, h - 48, 200, 34, text or _("Back"), "back", nil, { list = true })
end

-- ---- The menu ----------------------------------------------------------------

-- A small grid as an ornament, with a few digits.
local function logo(x, y, cell)
  local k = view.color
  local d = { 5, 3, 0, 0, 7, 0, 0, 6, 9 }
  for i = 0, 8 do
    local cx, cy = x + i % 3 * cell, y + i // 3 * cell
    view.fill(cx, cy, cell, cell, i == 4 and k.chosen or k.board)
    view.frame(cx, cy, cell + 1, cell + 1, k.line)
    if d[i + 1] ~= 0 then
      view.text(cx + cell / 2, cy + cell / 2, tostring(d[i + 1]), cell * 6 // 10, i % 2 == 0 and k.given or k.mine, "center", i % 2 == 0)
    end
  end
  view.frame(x - 1, y - 1, 3 * cell + 3, 3 * cell + 3, k.thick, 2)
end

function screens.menu(g)
  local w, h = view.start()
  local k = view.color
  local cx, top = w // 2, math.max(16, (h - (g.saved and 480 or 428)) // 2)
  logo(cx - 210, top, 30)
  view.text(cx - 96, top + 32, "Sudoku", 46, k.text, "left", true)
  view.text(cx - 94, top + 76, _("A new puzzle every time"), 15, k.dim)
  local x, y, bw = cx - 210, top + 116, 420
  if g.saved then
    view.button(x, y, bw, 40, _("Continue"), "continue", nil, { list = true, bold = true, px = 17,
      value = screens.level[g.saved.level] .. "  " .. clock(g.saved.time) })
    y = y + 52
  end
  view.text(x, y + 8, _("New game"), 15, k.dim, "left", true)
  y = y + 24
  local half = (bw - 10) // 2
  for i, l in ipairs(screens.levels) do
    local best = g.store.stat("best_" .. l)
    view.button(x + (i - 1) % 2 * (half + 10), y + (i - 1) // 2 * 50, half, 42, screens.level[l], "new", l,
      { list = true, px = 17, value = best > 0 and clock(best) or nil, left = true })
  end
  y = y + 112
  for i, b in ipairs { { _("Scoreboard"), "scores" }, { _("Achievements"), "achievements" }, { _("Statistics"), "stats" },
                       { _("Settings"), "settings" }, { _("How to play"), "help" }, { _("Quit"), "quit" } } do
    view.button(x + (i - 1) % 2 * (half + 10), y + (i - 1) // 2 * 42, half, 34, b[1], b[2], nil, { list = true })
  end
  local days = g.days()
  if days > 1 then
    view.text(cx, y + 142, ngettext("%d day in a row", "%d days in a row", days):format(days), 14, k.gold, "center", true)
  end
end

-- ---- The board ---------------------------------------------------------------

-- Where things are, for the window's size and the grid's.
function screens.layout(w, h, n)
  local side = 211 + math.max(0, (w - 760) // 6)
  local cell = math.min((h - 78) // n, (w - side - 72) // n)
  local board = cell * n
  local x = math.max(24, (w - board - side - 24) // 2)
  return { cell = cell, board = board, x = x, y = 48 + (h - 78 - board) // 2, side = side, px = x + board + 24 }
end

function screens.cell_at(l, n, x, y)
  local c, r = (x - l.x) // l.cell, (y - l.y) // l.cell
  if c >= 0 and c < n and r >= 0 and r < n then return (r * n + c + 1) | 0 end
end

local function draw_board(g, l, now)
  local k, r, s = view.color, g.round, g.settings
  local G, n, cell = r.g, r.g.n, l.cell
  local bad = grid.conflicts(r.v)
  local at = g.cell
  local digit = r.v[at] ~= 0 and r.v[at] or g.digit
  local lit = {}
  if g.hint and g.hint.unit then
    for _, c in ipairs(G.units[g.hint.unit]) do lit[c] = true end
  end
  for c = 1, G.cells do
    local x, y = l.x + (G.col[c] - 1) * cell, l.y + (G.row[c] - 1) * cell
    local d = r.v[c]
    local wrong = d ~= 0 and (bad[c] or (r.marks and r:wrong(c)))
    local fill = k.board
    if s.highlight then
      if G.sees[at][c] then fill = k.peer end
      if digit and d == digit then fill = k.same end
    end
    if lit[c] then fill = k.hint end
    if wrong then fill = k.wrong_back end
    if c == at then fill = g.hint and view.mix(k.hint, k.gold, 0.35) or k.chosen end
    local f = g.flash[c]
    if f and now > f and now < f + 500 then fill = view.mix(k.flash, fill, (now - f) / 500) end
    view.fill(x, y, cell, cell, fill)
    if d ~= 0 then
      local ink = wrong and k.wrong or r:given(c) and k.given or r.hinted[c] and k.hinted or k.mine
      view.text(x + cell / 2, y + cell / 2, tostring(d), cell * 58 // 100, ink, "center", r:given(c))
    elseif r.notes[c] ~= 0 then
      local high = n // 3
      for _, m in ipairs(grid.digits[r.notes[c]]) do
        local same = s.highlight and m == digit
        view.text(x + cell * ((m - 1) % 3 * 2 + 1) / 6, y + cell * ((m - 1) // 3 * 2 + 1) / (2 * high), tostring(m),
          n == 9 and cell * 25 // 100 or cell * 22 // 100, same and k.mine or k.note, "center", same)
      end
    end
  end
  for i = 1, n - 1 do
    view.fill(l.x + i * cell, l.y, 1, l.board, k.line)
    view.fill(l.x, l.y + i * cell, l.board, 1, k.line)
  end
  for i = 0, n do
    if i % 3 == 0 then view.fill(l.x + i * cell - 1, l.y - 1, 3, l.board + 3, k.thick) end
    if i % G.high == 0 then view.fill(l.x - 1, l.y + i * cell - 1, l.board + 3, 3, k.thick) end
  end
  local x, y = l.x + (G.col[at] - 1) * cell, l.y + (G.row[at] - 1) * cell
  view.frame(x + 1, y + 1, cell, cell, k.accent, 2)
  view.spot(l.x, l.y, l.board, l.board, "board")
end

local why = {
  box = _("In this box, only one place is left for %d."),
  row = _("In this row, only one place is left for %d."),
  column = _("In this column, only one place is left for %d."),
  cell = _("Only %d can go here: every other digit is ruled out."),
  look = _("Here goes %d."),
}
local after = {
  -- TRANSLATORS: these name what was used first, in "%s showed what cannot go where."
  locked = _("Locked digits"), pair = _("A pair"), hidden_pair = _("A hidden pair"), triple = _("A triple"),
  x_wing = _("An X-wing"), xy_wing = _("An XY-wing"),
}

function screens.hint_text(h)
  if h.kind == "wrong" then return _("This digit is wrong.") end
  local s = why[h.kind]:format(h.digit)
  if h.after then s = _("%s showed what cannot go where."):format(after[h.after]) .. " " .. s end
  return s
end

function screens.play(g, now)
  local w, h = view.start()
  local k, r = view.color, g.round
  local l = screens.layout(w, h, r.g.n)
  g.layout = l
  view.text(l.x, l.y - 24, screens.level[r.level], 18, k.text, "left", true)
  if g.settings.clock then view.text(l.x + l.board / 2, l.y - 24, clock(r.time), 20, k.text, "center", true) end
  if r.marks or r.mistakes > 0 then
    view.text(l.x + l.board, l.y - 24, _("Mistakes: %d"):format(r.mistakes), 15, r.mistakes > 0 and k.wrong or k.dim, "right")
  end
  draw_board(g, l, now)

  local x, y, gap = l.px, l.y, 6
  local size = math.min((l.side - 2 * gap) // 3, 72)
  local rows = r.g.n // 3
  local tall = math.min(size, 62)
  for d = 1, r.g.n do
    local left = r:left(d)
    view.button(x + (d - 1) % 3 * (size + gap), y + (d - 1) // 3 * (tall + gap), size, tall, tostring(d), "digit", d,
      { px = 28, bold = true, off = left == 0, badge = left > 0 and tostring(left) or nil, on = g.digit == d and left > 0 })
  end
  y = y + rows * (tall + gap) + 6
  local bw = (3 * size + 2 * gap - gap) // 2
  local tools = {
    { g.noting and _("Notes: on") or _("Notes: off"), "notes", { on = g.noting } },
    { _("All notes"), "all_notes" },
    { _("Undo"), "undo", { off = #r.past == 0 } }, { _("Redo"), "redo", { off = #r.future == 0 } },
    { _("Erase"), "erase" }, { g.hint and _("Show it") or _("Hint"), "hint", { on = g.hint ~= nil } },
    { _("Pause"), "pause" }, { _("Menu"), "back" },
  }
  for i, t in ipairs(tools) do
    local o = t[3] or {}
    o.px = 14
    view.button(x + (i - 1) % 2 * (bw + gap), y + (i - 1) // 2 * 36, bw, 30, t[1], t[2], nil, o)
  end
  y = y + 4 * 36 + 8
  local wide = 3 * size + 2 * gap
  if g.hint then
    y = view.para(x, y, wide, screens.hint_text(g.hint), 14, k.text)
  elseif g.message then
    y = view.para(x, y, wide, g.message, 14, k.wrong)
  end
  if r.hints > 0 then
    local s = r:counts() and ngettext("%d hint used", "%d hints used", r.hints):format(r.hints)
      or _("Practice: more than %d hints"):format(round.MAX_HINTS)
    view.para(x, y + 4, wide, s, 13, k.dim)
  end
end

local function panel(w, h, pw, ph)      -- a card over what is there
  local x, y = (w - pw) // 2, (h - ph) // 2
  view.fill(x + 5, y + 5, pw, ph, view.mix(view.color.back, 0, 0.35))
  view.fill(x, y, pw, ph, view.color.card)
  view.frame(x, y, pw, ph, view.color.thick, 2)
  view.hot, view.list = {}, 0
  return x, y
end

function screens.paused(g)              -- the grid is not shown: no thinking on
  local w, h = view.start()
  local k, r = view.color, g.round
  local x, y = panel(w, h, 380, 250)
  view.text(w / 2, y + 40, _("Pause"), 28, k.text, "center", true)
  view.text(w / 2, y + 80, screens.level[r.level] .. "  " .. clock(r.time), 17, k.dim, "center")
  view.text(w / 2, y + 106, ("%d / %d"):format(r:filled(), r.g.cells), 15, k.dim, "center")
  view.button(x + 40, y + 136, 300, 40, _("Go on"), "resume", nil, { list = true, bold = true, px = 17 })
  view.button(x + 40, y + 186, 300, 34, _("Menu"), "back", nil, { list = true })
end

function screens.confirm(g)
  local w, h = view.start()
  local x, y = panel(w, h, 440, 200)
  view.para(x + 30, y + 28, 380, _("There is an unfinished puzzle. A new game takes its place."), 17, view.color.text)
  view.button(x + 30, y + 140, 185, 36, _("New game"), "make", g.wanted, { list = true })
  view.button(x + 225, y + 140, 185, 36, _("Back"), "back", nil, { list = true })
end

function screens.making(_g, now)
  local w, h = view.start()
  local n = now // 180 % 9
  logo(w // 2 - 45, h // 2 - 80, 30)
  view.fill(w // 2 - 45 + n % 3 * 30 + 1, h // 2 - 80 + n // 3 * 30 + 1, 29, 29, view.color.accent)
  view.text(w / 2, h / 2 + 50, _("Making a new puzzle..."), 17, view.color.dim, "center")
end

function screens.won(g, now)
  screens.play(g, now)
  local w, h = view.color and g.w, g.h
  local k, r, res = view.color, g.round, g.result
  if now < res.from + 1300 then view.hot = {} return end       -- first the wave over the grid
  local x, y = panel(w, h, 440, 372)
  view.text(w / 2, y + 36, _("Solved!"), 32, k.text, "center", true)
  view.text(w / 2, y + 72, screens.level[r.level] .. "  " .. clock(r.time), 18, k.dim, "center")
  if res.points then
    view.text(w / 2, y + 112, ngettext("%d point", "%d points", res.points):format(res.points), 26, k.accent, "center", true)
    local s = r.mistakes == 0 and r.hints == 0 and _("No mistakes, no hints")
      or _("Mistakes: %d   Hints: %d"):format(r.mistakes, r.hints)
    view.text(w / 2, y + 142, s, 15, k.dim, "center")
    if res.best then view.text(w / 2, y + 168, _("Your best time so far!"), 16, k.gold, "center", true) end
  else
    view.para(x + 40, y + 100, 360, _("With so many hints this was practice: it is not on the scoreboard."), 15, k.dim)
  end
  if res.place then
    view.text(x + 40, y + 200, _("Place %d. Your name:"):format(res.place), 15, k.text)
    view.fill(x + 40, y + 214, 360, 32, k.board)
    view.frame(x + 40, y + 214, 360, 32, g.naming and k.accent or k.line, g.naming and 2 or 1)
    local cursor = g.naming and now // 500 % 2 == 0 and "|" or ""
    view.text(x + 50, y + 230, g.name .. cursor, 17, k.text)
    view.spot(x + 40, y + 214, 360, 32, "name")
  end
  view.button(x + 40, y + 262, 360, 40, _("Another one"), "make", r.level, { list = true, bold = true, px = 17, on = false })
  view.button(x + 40, y + 312, 175, 34, _("Scoreboard"), "scores", r.level, { list = true })
  view.button(x + 225, y + 312, 175, 34, _("Menu"), "menu", nil, { list = true })
end

-- Paper scraps for a solved puzzle: main.lua moves them.
function screens.confetti(g)
  for _, p in ipairs(g.scraps) do view.fill(p.x, p.y, p.w, p.h, p.color) end
end

-- ---- The other pages ---------------------------------------------------------

function screens.scores(g)
  local w, h = view.start()
  local k = view.color
  title(w, _("Scoreboard"))
  local tw = math.min(160, (w - 60) // 4)
  local x = (w - 4 * tw) // 2
  for i, l in ipairs(screens.levels) do
    view.button(x + (i - 1) * tw, 62, tw - 6, 32, screens.level[l], "scores", l, { list = true, on = l == g.level })
  end
  local left, right = (w - 660) // 2, (w + 660) // 2
  local cols = { { left + 30, "right" }, { left + 46, "left" }, { left + 290, "right" }, { left + 385, "right" },
                 { left + 470, "right" }, { left + 540, "right" }, { right - 6, "right" } }
  local function row(y, cells, px, ink, bold)
    for i, c in ipairs(cells) do view.text(cols[i][1], y, c, px, ink, cols[i][2], bold) end
  end
  -- TRANSLATORS: short: the heads of the scoreboard's columns
  row(118, { "", _("Name"), _("Points"), _("Time"), _("Mistakes"), _("Hints"), _("Date") }, 13, k.dim)
  local list = g.board[g.level]
  for i = 1, scores.SIZE do
    local y, e = 144 + (i - 1) * 34, list[i]
    view.fill(left, y - 16, 660, 32, e and e == g.fresh and k.hint or i % 2 == 1 and k.card or k.back)
    if e then
      row(y, { tostring(i), e.name ~= "" and e.name or "-", tostring(e.points), clock(e.time), tostring(e.mistakes),
        tostring(e.hints), os.date("%Y-%m-%d", e.date) }, 16, i <= 3 and k.gold or k.text, i <= 3)
    else
      row(y, { tostring(i), "" }, 15, k.dim)
    end
  end
  back(w, h)
end

function screens.achievements(g)
  local w, h = view.start()
  local k = view.color
  title(w, _("Achievements"))
  if not g.goals then
    view.para((w - 480) // 2, 120, 480, _("Achievements are kept when the game is installed and started from the desktop or the Games app."),
      16, k.dim)
    return back(w, h)
  end
  local have = 0
  for _, a in ipairs(g.goals) do if a.unlocked then have = have + 1 end end
  view.text(w / 2, 62, ("%d / %d"):format(have, #g.goals), 15, k.dim, "center")
  local rows = (#g.goals + 1) // 2
  local cw, ch = math.min(360, (w - 40) // 2), math.min(60, (h - 140) // rows)
  local x0 = (w - 2 * cw) // 2
  for i, a in ipairs(g.goals) do
    local x, y = x0 + (i - 1) // rows * cw, 78 + (i - 1) % rows * ch
    local open = a.unlocked
    view.fill(x + 2, y + 1, cw - 4, ch - 3, open and k.card or view.mix(k.back, k.card, 0.4))
    local badge = open and a.icon or "assets/badges/locked.png"
    local size = ch - 12
    if badge and badge:sub(1, 1) ~= "/" then badge = g.dir .. "/" .. badge end
    if not (badge and view.image(badge, x + 8, y + 5, size)) then view.fill(x + 8, y + 5, size, size, open and k.gold or k.line) end
    local tx, room = x + size + 16, cw - size - 24
    local secret = a.hidden and not open
    local head = secret and _("A secret") or a.title
    local text = secret and _("It shows itself when you find it.") or a.description
    if not open and a.goal and a.goal > 1 then
      local far = math.min(a.goal, a.progress or 0)
      local s = ("%d/%d"):format(far, a.goal)
      view.text(x + cw - 10, y + 12, s, 11, k.dim, "right")
      view.fill(tx, y + ch - 8, room, 3, k.line)
      view.fill(tx, y + ch - 8, room * far // a.goal, 3, k.accent)
    end
    view.text(tx, y + 12, head, view.fit(head, room - 44, 14, true), open and k.text or k.dim, "left", true)
    local px = 12
    while px > 9 and view.para(0, 0, room, text, px, 0, false, true) > ch - 20 do px = px - 1 end
    view.para(tx, y + 19, room, text, px, k.dim)
  end
  back(w, h)
end

function screens.stats(g)
  local w, h = view.start()
  local k, stat = view.color, g.store.stat
  title(w, _("Statistics"))
  local left = (w - 660) // 2
  for i, l in ipairs(screens.levels) do view.text(left + 270 + (i - 1) * 110, 92, screens.level[l], 15, k.dim, "center", true) end
  local rows = {
    { _("Started"), function(l) return tostring(stat("started_" .. l)) end },
    { _("Solved"), function(l) return tostring(stat("solved_" .. l)) end },
    { _("Without mistake or hint"), function(l) return tostring(stat("clean_" .. l)) end },
    { _("Best time"), function(l) local b = stat("best_" .. l) return b > 0 and clock(b) or "-" end },
    { _("Average time"), function(l)
      local n = stat("solved_" .. l)
      return n > 0 and clock(stat("time_" .. l) // n) or "-"
    end },
    { _("Most points"), function(l) return g.board[l][1] and tostring(g.board[l][1].points) or "-" end },
  }
  for i, r in ipairs(rows) do
    local y = 126 + (i - 1) * 38
    view.fill(left, y - 17, 660, 34, i % 2 == 1 and k.card or k.back)
    view.text(left + 12, y, r[1], view.fit(r[1], 200, 15), k.text)
    for j, l in ipairs(screens.levels) do view.text(left + 270 + (j - 1) * 110, y, r[2](l), 17, k.text, "center", true) end
  end
  local all = { { _("Puzzles solved"), stat("solved") }, { _("Days in a row"), g.days() }, { _("Most days in a row"), stat("most_days") } }
  for i, a in ipairs(all) do
    local x = left + (i - 1) * 220
    view.fill(x, 366, 212, 84, k.card)
    view.text(x + 106, 398, tostring(a[2]), 30, k.accent, "center", true)
    view.text(x + 106, 432, a[1], view.fit(a[1], 200, 14), k.dim, "center")
  end
  back(w, h)
end

function screens.settings(g)
  local w, h = view.start()
  title(w, _("Settings"))
  local s = g.settings
  -- TRANSLATORS: the colours of the game: as the user's windows, light, dark, like paper
  local themes = { auto = _("As my windows"), light = _("Light"), dark = _("Dark"), paper = _("Paper") }
  local function yes(b) return b and _("on") or _("off") end
  local x, y, bw = (w - 480) // 2, 78, 480
  for i, r in ipairs {
    { _("Colours"), "theme", themes[s.theme] or themes.auto },
    { _("Sounds"), "sound", yes(s.sound) },
    { _("Show mistakes at once"), "marks", yes(s.marks) },
    { _("Light up the row, the column and equal digits"), "highlight", yes(s.highlight) },
    { _("Tidy the notes when a digit is written"), "tidy", yes(s.tidy) },
    { _("Show the clock"), "clock", yes(s.clock) },
  } do
    view.button(x, y + (i - 1) * 46, bw, 38, r[1], "set", r[2], { list = true, value = r[3] })
  end
  view.para(x, y + 6 * 46 + 8, bw, _("\"Show mistakes at once\" holds from the next puzzle on. Without it only a full grid is checked."),
    13, view.color.dim)
  back(w, h)
end

function screens.help(_g)
  local w, h = view.start()
  local k = view.color
  title(w, _("How to play"))
  local x, bw = (w - 690) // 2, 690
  local y = view.para(x, 62, bw, _("Fill the grid so that each row, each column and each box holds every digit once: 1 to 9, or 1 to 6 in the mini one, whose boxes are two rows high and three columns wide. Every puzzle has exactly one solution, and none needs guessing."),
    14, k.text) + 10
  for _i, r in ipairs {
    { _("Arrows, mouse"), _("choose a cell"), _("stick, D-pad") },
    { "1 - 9", _("write the digit; the same again takes it away"), _("LB, RB choose it, A writes") },
    { _("Shift + digit, N"), _("a note; N: write notes all the time"), "X" },
    { "A", _("all the notes the rules allow"), "-" },
    { _("Backspace, 0"), _("empty the cell"), "B" },
    { "Z, Y", _("undo, redo"), "Back" },
    { "H", _("a hint: what comes next and why; H or Enter again writes it"), "Y" },
    { "Tab", _("the next empty cell"), "-" },
    { "P, Esc", _("pause; the menu (the game is kept)"), "Start" },
  } do
    view.fill(x, y, bw, 28, _i % 2 == 1 and k.card or k.back)
    view.text(x + 8, y + 14, r[1], view.fit(r[1], 130, 13, true), k.text, "left", true)
    view.text(x + 146, y + 14, r[2], view.fit(r[2], 350, 13), k.text)
    view.text(x + 506, y + 14, r[3], view.fit(r[3], 178, 13), k.dim)
    y = y + 28
  end
  view.para(x, y + 10, bw, _("Points: up to twice as many when you are quick; a mistake costs a twentieth and a hint a tenth. With more than %d hints the puzzle is practice and does not count.")
    :format(round.MAX_HINTS), 13, k.dim)
  back(w, h)
end

return screens
