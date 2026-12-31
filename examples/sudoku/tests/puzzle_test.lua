-- puzzle_test: the rules, the solver, the logic and the puzzles made.
local test = require "test"
local grid = require "grid"
local logic = require "logic"
local maker = require "maker"

local WIKI = "530070000600195000098000060800060003400803001700020006060000280000419005000080079"
local DONE = "534678912672195348198342567859761423426853791713924856961537284287419635345286179"

test.case("a grid is read and written", function()
  test.eq(grid.format(grid.parse(WIKI)), WIKI)
  test.eq(grid.parse(WIKI:gsub("0", ".") .. ""), grid.parse(WIKI))
  test.eq(grid.parse("123"), nil)
  test.eq(grid.parse(("x"):rep(81)), nil)
end)

test.case("each cell has 20 peers, each unit 9 cells", function()
  local g = grid.of(grid.empty(9))
  for c = 1, 81 do test.eq(#g.peers[c], 20) end
  for u = 1, 27 do test.eq(#g.units[u], 9) end
end)

test.case("the mini one: 6 x 6, boxes 2 high and 3 wide", function()
  local g = grid.of(grid.empty(6))
  test.eq(g.units[13], { 1, 2, 3, 7, 8, 9 }, "the first box")
  test.eq(g.units[18], { 28, 29, 30, 34, 35, 36 }, "the last box")
  for c = 1, 36 do test.eq(#g.peers[c], 12) end
  test.eq(grid.parse(("7"):rep(36)), nil, "no digit over 6")
end)

test.case("the solver finds the solution and counts", function()
  local n, s = grid.solve(grid.parse(WIKI), 2)
  test.eq(n, 1)
  test.eq(grid.format(s), DONE)
  local v = grid.parse(DONE)
  for c = 1, 81 do if v[c] == 1 or v[c] == 2 then v[c] = 0 end end
  test.eq((grid.solve(v, 5)) >= 2, true, "1 and 2 can change places")
  v = grid.parse(WIKI)
  v[3] = 5
  test.eq((grid.solve(v, 2)), 0, "5 twice in a row")
end)

test.case("conflicts are the digits seen twice", function()
  local v = grid.parse(WIKI)
  test.eq(next(grid.conflicts(v)), nil)
  v[3] = 5
  test.eq(grid.conflicts(v), { [1] = true, [3] = true })
end)

test.case("a known easy puzzle is graded by single steps", function()
  test.ok(logic.grade(grid.parse(WIKI)) <= 1)
end)

-- One that is published as needing more than logic without guessing has here.
test.case("one that needs guessing is refused", function()
  test.eq(logic.grade(grid.parse("800000000003600000070090200050007000000045700000100030001000068008500010090000400")), nil)
end)

-- Every step must agree with the solution: put the right digit, rule out
-- only wrong ones. Over many puzzles, and each kind of step has to occur.
test.case("no step is ever wrong, and every kind occurs", function()
  local seen, n = {}, 0
  local none = grid.empty(9)
  while n < 150 do
    n = n + 1
    local _, sol = grid.solve(none, 1, math.random)
    local v = grid.copy(sol)
    for _ = 1, 160 do
      local c = math.random(81)
      local d = v[c]
      v[c] = 0
      if d ~= 0 and grid.solve(v, 2) ~= 1 then v[c] = d end
    end
    local s = logic.start(v)
    while true do
      local step = logic.step(s)
      if not step then break end
      seen[step.kind] = true
      if step.cell then
        test.eq(step.digit, sol[step.cell], step.kind)
      else
        for _, r in ipairs(step.remove) do
          test.eq(r[2] & grid.bit[sol[r[1]]], 0, step.kind .. " in " .. grid.format(v))
        end
      end
      logic.apply(s, step)
    end
  end
  for _, k in ipairs { "box", "row", "column", "cell", "locked", "pair", "hidden_pair", "triple", "x_wing", "xy_wing" } do
    test.ok(seen[k], k)
  end
end)

for _, level in ipairs(maker.levels) do
  test.case("puzzles made: " .. level, function()
    local before = {}
    local from, worst = os.clock(), 0
    for _ = 1, 12 do
      local t = os.clock()
      local v, sol, clues, grade = maker.make(level)
      worst = math.max(worst, os.clock() - t)
      local n, s = grid.solve(v, 2)
      test.eq(n, 1, "one solution")
      test.eq(s, sol)
      local have = 0
      for c = 1, #v do
        if v[c] ~= 0 then have = have + 1 end
        test.eq(v[c] ~= 0, v[#v + 1 - c] ~= 0, "the same upside down")
      end
      test.eq(have, clues)
      test.ok(maker.fits(level, clues, logic.grade(v)), "as hard as it says")
      test.eq(before[grid.format(v)], nil, "a new one each time")
      before[grid.format(v)] = true
    end
    print(("  12 %s puzzles in %.2f s, the slowest %.2f s"):format(level, os.clock() - from, worst))
  end)
end

test.case("a hint is always the right digit, up to the end", function()
  for _ = 1, 4 do
    local v, sol = maker.make("hard")
    for _ = 1, 81 do
      local h = logic.hint(v)
      if not h then break end
      test.eq(h.digit, sol[h.cell])
      v[h.cell] = h.digit
    end
    test.eq(v, sol)
  end
end)
