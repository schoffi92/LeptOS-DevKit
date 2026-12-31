-- round_test: playing, undoing, saving, the scoreboard, the achievements.
local test = require "test"
local grid = require "grid"
local round = require "round"
local scores = require "scores"
local goals = require "goals"

local P = "530070000600195000098000060800060003400803001700020006060000280000419005000080079"
local DONE = "534678912672195348198342567859761423426853791713924856961537284287419635345286179"
local MINI = "123456456123231564564231312645645300"
local function new(marks) return round.new("easy", grid.parse(P), grid.parse(DONE), marks) end

test.case("a given number stays", function()
  local r = new()
  test.eq(r:put(1, 9), nil)
  test.eq(r:erase(1), nil)
  test.eq(r.v[1], 5)
end)

test.case("right, wrong, the same again", function()
  local r = new()
  test.eq(r:put(3, 4).wrong, nil)
  test.eq(r:put(4, 9).wrong, true)
  test.eq(r.mistakes, 1)
  r:put(4, 9)
  test.eq(r.v[4], 0, "the same digit again takes it away")
  test.eq(r:put(4, 0), nil)
  test.eq(r:put(4, 10), nil)
end)

test.case("notes: written, tidied, undone", function()
  local r = new()
  r:note(3, 4)
  r:note(4, 4)
  r:note(4, 6)
  r:put(3, 4, true)
  test.eq(r.notes[4], grid.bit[6], "4 went from the row")
  test.eq(r.notes[3], 0)
  r:undo()
  test.eq(r.notes[4], grid.bit[4] | grid.bit[6])
  test.eq(r.v[3], 0)
  r:redo()
  test.eq(r.v[3], 4)
  test.eq(r:redo(), false)
  r:put(4, 9, true)
  test.eq(r.notes[6], 0)
  test.eq(r:undo() and r:undo() and r:undo() and r:undo() and r:undo(), true)
  test.eq(r:undo(), false)
  test.eq(r.v, grid.parse(P))
end)

test.case("all the notes are what the rules allow", function()
  local r = new()
  r:note_all()
  test.eq(r.notes[3], grid.bit[1] | grid.bit[2] | grid.bit[4])
  test.eq(r.notes[1], 0)
end)

test.case("rows, columns and boxes that are finished", function()
  local r = new()
  r:put(3, 4) r:put(10 + 1, 7) r:put(10 + 2, 2)
  test.eq(r:put(19, 1).units, { 19 }, "the first box")
end)

test.case("to the end by hints; the last one is it", function()
  local r = new()
  local out
  while not r.done do
    local h = r:hint()
    out = r:take(h, true)
    test.eq(r:put(h.cell, 1), nil, "a hint's digit stays")
  end
  test.eq(out.done, true)
  test.eq(r.v, grid.parse(DONE))
  test.eq(r:counts(), false)
  test.eq(goals.earned(r, { solved = 1, days = 1, board = 0, hour = 1 }), {}, "nothing for practice")
end)

test.case("a hint finds a wrong digit first", function()
  local r = new()
  r:put(4, 9)
  local h = r:hint()
  test.eq(h, { cell = 4, kind = "wrong" })
  r:take(h)
  test.eq(r.v[4], 0)
end)

test.case("without marks only a full, wrong grid counts", function()
  local r = round.new("mini", grid.parse(MINI), select(2, grid.solve(grid.parse(MINI), 2)), false)
  test.eq(r:put(35, 2).wrong, nil)
  test.eq(r.mistakes, 0)
  local out = r:put(36, 1)
  test.eq(out.full, true)
  test.eq(r.mistakes, 1)
  r:put(35, 1)
  test.eq(r:put(36, 2).done, true)
end)

test.case("saved and read again", function()
  local r = new()
  r:put(3, 4) r:put(4, 9) r:note(6, 8) r:note(6, 2) r:take(r:hint()) r:undo()
  r.time, r.pad_only = 754.9, false
  local s = round.load(r:save())
  for _, k in ipairs { "v", "notes", "hinted", "mistakes", "hints", "undone", "noted", "pad_only", "marks", "level", "solution" } do
    test.eq(s[k], r[k], k)
  end
  test.eq(s.time, 754)
end)

test.case("a damaged save is refused, never an error", function()
  local text = new():save()
  test.eq(round.load(nil), nil)
  test.eq(round.load(""), nil)
  for i = 1, #text - 1 do test.eq(round.load(text:sub(1, i)), nil, "cut at " .. i) end
  for _ = 1, 3000 do
    local i = math.random(#text)
    round.load(text:sub(1, i - 1) .. string.char(math.random(0, 255)) .. text:sub(i + 1))
  end
  test.eq(round.load((text:gsub("values 5", "values 6"))), nil, "a given that changed")
  test.eq(round.load((text:gsub("givens %d+", "givens " .. ("0"):rep(81)):gsub("values %d+", "values " .. ("0"):rep(81)))), nil,
          "more than one solution")
end)

test.case("points", function()
  test.eq(scores.points("easy", 0, 0, 0), 2000)
  test.eq(scores.points("easy", 300, 0, 0), 1500)
  test.eq(scores.points("easy", 9999, 0, 0), 1000)
  test.eq(scores.points("easy", 9999, 2, 1), 800)
  test.eq(scores.points("easy", 9999, 99, 5), 100)
  test.ok(scores.points("hard", 3600, 0, 0) > scores.points("medium", 700, 0, 0))
end)

test.case("the scoreboard: ten, in order, saved", function()
  local t = scores.load(nil)
  for i = 1, 12 do scores.add(t, "hard", { points = i * 10, time = 5, mistakes = 0, hints = 0, date = i, name = "P" .. i }) end
  test.eq(#t.hard, 10)
  test.eq(t.hard[1].name, "P12")
  test.eq(scores.add(t, "hard", { points = 1, time = 1, mistakes = 0, hints = 0, date = 1, name = "" }), nil)
  test.eq(scores.add(t, "hard", { points = 120, time = 4, mistakes = 0, hints = 0, date = 1, name = "a\tb\nc" }), 1, "faster")
  t.hard[1].name = "a b c"
  test.eq(scores.load(scores.save(t)), t)
  test.eq(#scores.load("hard\t1\n\tx\nnone\t1\t1\t1\t1\t1\tx\nhard\t5\t1\t1\t1\t1\tok\n").hard, 1, "broken lines are left out")
  test.eq(scores.name("  Őrült Űrhajós Ödön "), "Őrült Űrhajós", "14 letters, not bytes")
end)

test.case("achievements", function()
  local function ids(r, a)
    local s = {}
    for _, e in ipairs(goals.earned(r, a)) do s[e[1]] = e[2] or true end
    return s
  end
  local about = { solved = 7, days = 2, board = 3, hour = 12 }
  local r = new()
  r.time, r.pad_only = 200, false
  test.eq(ids(r, about), { first = true, century = 7, week = 2, top_ten = 3, quick = true })
  r.level, r.time, r.noted, r.undone = "hard", 1199, true, 30
  about.hour = 3
  test.eq(ids(r, about), { first = true, century = 7, week = 2, top_ten = 3, hard = true, flawless = true, lightning = true,
                           night_owl = true, second_thoughts = true })
  r.mistakes = 1
  test.eq(ids(r, about).flawless, nil)
  test.eq(goals.streak(10, 9, 3), 4)
  test.eq(goals.streak(10, 10, 3), 3)
  test.eq(goals.streak(10, 7, 3), 1)
  test.eq(goals.streak(10, 0, 0), 1)
end)
