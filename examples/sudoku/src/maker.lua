-- maker: new puzzles. A random full grid, from which numbers are taken away
-- two by two (the picture stays the same turned upside down) as long as
-- there is one solution; then logic.grade says whether it is as hard as
-- wanted, and if not, it starts over.
--
--   mini     6 x 6: 12 to 16 numbers, easy as well
--   easy     36 to 40 numbers; at each step some cell or place is plain
--   medium   28 to 32 numbers; plain steps too, but looking at the boxes
--            alone is not enough
--   hard     as few as can be; needs pairs, locked digits, triples, X-wings
--            or XY-wings, but never a guess
local grid = require "grid"
local logic = require "logic"

local maker = {}

maker.levels = { "mini", "easy", "medium", "hard" }

local want = {
  mini = { n = 6, clues = { 12, 16 }, grade = { [0] = true, [1] = true } },
  easy = { clues = { 36, 40 }, grade = { [0] = true, [1] = true } },
  medium = { clues = { 28, 32 }, grade = { [1] = true } },
  hard = { clues = { 17, 30 }, grade = { [2] = true, [3] = true } },
}

function maker.fits(level, clues, grade)
  local w = want[level]
  return clues >= w.clues[1] and clues <= w.clues[2] and w.grade[grade] == true
end

-- random(n): 1..n, math.random unless given. rest(), if given, is called
-- often: a window gets its turn there (coroutine.yield). Returns the puzzle,
-- its solution, how many numbers it has, its grade.
function maker.make(level, random, rest)
  random, rest = random or math.random, rest or function() end
  local w = assert(want[level], level)
  local none = grid.empty(w.n or 9)
  local cells = #none
  while true do
    local _, solution = grid.solve(none, 1, random)
    local v, clues, order = grid.copy(solution), cells, {}
    for c = 1, (cells + 1) // 2 do order[c] = c end
    for i = #order, 2, -1 do
      local j = random(i)
      order[i], order[j] = order[j], order[i]
    end
    local stop = level == "hard" and 0 or w.clues[1] + random(w.clues[2] - w.clues[1] - 1)
    for _, c in ipairs(order) do
      if clues <= stop then break end
      local o = cells + 1 - c
      local a, b = v[c], v[o]
      v[c], v[o] = 0, 0
      if grid.solve(v, 2) == 1 then
        clues = clues - (c == o and 1 or 2)
      else
        v[c], v[o] = a, b
      end
      rest()
    end
    local grade = logic.grade(v)
    if grade and maker.fits(level, clues, grade) then return v, solution, clues, grade end
    rest()
  end
end

return maker
