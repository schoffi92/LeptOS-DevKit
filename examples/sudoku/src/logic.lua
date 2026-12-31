-- logic: solving as a person does, step by step, without ever guessing. The
-- maker grades puzzles with it, and the hints come from it.
--
-- A step has a level: 1 puts a digit (cell, digit); 2 and 3 only rule
-- digits out (remove: a list of { cell, mask }), which makes a later step
-- possible. kind names it:
--   1  box, row, column (the only place there), cell (the only digit there)
--   2  locked, pair, hidden_pair
--   3  triple, x_wing, xy_wing
local grid = require "grid"
local bit, size = grid.bit, grid.size

local logic = {}

function logic.start(v)
  return { g = grid.of(v), v = grid.copy(v), c = grid.candidates(v) }
end

-- The only place for a digit in the units from..to.
local function hidden_single(s, from, to, kind)
  for u = from, to do
    local once, twice = 0, 0
    for _, c in ipairs(s.g.units[u]) do
      twice = twice | (once & s.c[c])
      once = once | s.c[c]
    end
    once = once & ~twice
    if once ~= 0 then
      for _, c in ipairs(s.g.units[u]) do
        if s.c[c] & once ~= 0 then
          return { level = 1, kind = kind, unit = u, cell = c, digit = grid.digits[s.c[c] & once][1] }
        end
      end
    end
  end
end

local function naked_single(s)
  for c = 1, s.g.cells do
    if size[s.c[c]] == 1 then
      return { level = 1, kind = "cell", cell = c, digit = grid.digits[s.c[c]][1] }
    end
  end
end

-- The step that takes mask from cells (those not in keep), or nil if it
-- takes nothing.
local function removal(s, level, kind, cells, mask, keep)
  local out = {}
  for _, c in ipairs(cells) do
    if not keep[c] and s.c[c] & mask ~= 0 then out[#out + 1] = { c, s.c[c] & mask } end
  end
  return out[1] and { level = level, kind = kind, remove = out }
end

-- A digit whose places in one unit all lie in a second one: it goes from
-- the rest of the second.
local function locked(s)
  for u = 1, 3 * s.g.n do
    for d = 1, s.g.n do
      local keep, first, same = {}, nil, nil
      for _, c in ipairs(s.g.units[u]) do
        if s.c[c] & bit[d] ~= 0 then
          keep[c] = true
          local in_box, r, k = 2 * s.g.n + s.g.box[c], s.g.row[c], s.g.n + s.g.col[c]
          if not first then
            first, same = c, u > 2 * s.g.n and { r, k } or { in_box }
          else
            for i, x in pairs(same) do
              if x ~= in_box and x ~= r and x ~= k then same[i] = nil end
            end
          end
        end
      end
      if first then
        for _, x in pairs(same) do
          local step = removal(s, 2, "locked", s.g.units[x], bit[d], keep)
          if step then return step end
        end
      end
    end
  end
end

-- n cells of a unit that hold only n digits between them: these go from the
-- unit's other cells.
local function naked_set(s, n, level, kind)
  for u = 1, 3 * s.g.n do
    local t = {}
    for _, c in ipairs(s.g.units[u]) do
      if s.c[c] ~= 0 and size[s.c[c]] <= n then t[#t + 1] = c end
    end
    for i = 1, #t - 1 do
      for j = i + 1, #t do
        local two = s.c[t[i]] | s.c[t[j]]
        if n == 2 then
          if size[two] == 2 then
            local step = removal(s, level, kind, s.g.units[u], two, { [t[i]] = true, [t[j]] = true })
            if step then return step end
          end
        else
          for k = j + 1, #t do
            local three = two | s.c[t[k]]
            if size[three] == 3 then
              local step = removal(s, level, kind, s.g.units[u], three, { [t[i]] = true, [t[j]] = true, [t[k]] = true })
              if step then return step end
            end
          end
        end
      end
    end
  end
end

-- Two digits with the same two places in a unit: nothing else goes there.
local function hidden_pair(s)
  for u = 1, 3 * s.g.n do
    local at = {}
    for d = 1, s.g.n do
      at[d] = 0
      for i, c in ipairs(s.g.units[u]) do
        if s.c[c] & bit[d] ~= 0 then at[d] = at[d] | bit[i] end
      end
    end
    for a = 1, s.g.n - 1 do
      if size[at[a]] == 2 then
        for b = a + 1, s.g.n do
          if at[b] == at[a] then
            local cells = {}
            for _, i in ipairs(grid.digits[at[a]]) do cells[#cells + 1] = s.g.units[u][i] end
            local step = removal(s, 2, "hidden_pair", cells, s.g.all & ~(bit[a] | bit[b]), {})
            if step then return step end
          end
        end
      end
    end
  end
end

-- A digit that has the same two columns in two rows (or the other way
-- round): it goes from the rest of those columns.
local function x_wing(s)
  for turned = 0, 1 do
    local base, cover = turned == 0 and 0 or s.g.n, turned == 0 and s.g.n or 0
    for d = 1, s.g.n do
      local seen = {}
      for l = 1, s.g.n do
        local m = 0
        for i, c in ipairs(s.g.units[base + l]) do
          if s.c[c] & bit[d] ~= 0 then m = m | bit[i] end
        end
        if size[m] == 2 then
          if seen[m] then
            local keep = {}
            for _, x in ipairs { l, seen[m] } do
              for _, c in ipairs(s.g.units[base + x]) do keep[c] = true end
            end
            for _, i in ipairs(grid.digits[m]) do
              local step = removal(s, 3, "x_wing", s.g.units[cover + i], bit[d], keep)
              if step then return step end
            end
          end
          seen[m] = l
        end
      end
    end
  end
end

-- A cell xy that sees a cell xz and a cell yz: one of those two is z, so z
-- goes from every cell that sees both.
local function xy_wing(s)
  for p = 1, s.g.cells do
    if size[s.c[p]] == 2 then
      local wings = {}
      for _, c in ipairs(s.g.peers[p]) do
        if size[s.c[c]] == 2 and size[s.c[c] & s.c[p]] == 1 then wings[#wings + 1] = c end
      end
      for i = 1, #wings - 1 do
        for j = i + 1, #wings do
          local a, b = wings[i], wings[j]
          local z = s.c[a] & s.c[b] & ~s.c[p]
          if z ~= 0 and (s.c[a] | s.c[b]) & s.c[p] == s.c[p] then
            local both = {}
            for _, c in ipairs(s.g.peers[a]) do
              if s.g.sees[b][c] and c ~= p then both[#both + 1] = c end
            end
            local step = removal(s, 3, "xy_wing", both, z, {})
            if step then return step end
          end
        end
      end
    end
  end
end

-- The easiest next step, or nil: it is solved, or needs more than this.
function logic.step(s)
  local n = s.g.n
  return hidden_single(s, 2 * n + 1, 3 * n, "box") or hidden_single(s, 1, n, "row")
    or hidden_single(s, n + 1, 2 * n, "column")
    or naked_single(s) or locked(s) or naked_set(s, 2, 2, "pair") or hidden_pair(s)
    or naked_set(s, 3, 3, "triple") or x_wing(s) or xy_wing(s)
end

function logic.apply(s, step)
  if step.cell then
    s.v[step.cell], s.c[step.cell] = step.digit, 0
    for _, p in ipairs(s.g.peers[step.cell]) do s.c[p] = s.c[p] & ~bit[step.digit] end
  else
    for _, r in ipairs(step.remove) do s.c[r[1]] = s.c[r[1]] & ~r[2] end
  end
end

local function full(v)
  for c = 1, #v do if v[c] == 0 then return false end end
  return true
end

-- How hard a puzzle is: 0 when looking for the only place in each box is
-- enough, else the level of its hardest step; nil when it needs guessing.
function logic.grade(v)
  local s, hardest = logic.start(v), 0
  while not full(s.v) do
    local step = logic.step(s)
    if not step then return nil end
    if step.kind ~= "box" then hardest = math.max(hardest, step.level) end
    logic.apply(s, step)
  end
  return hardest
end

-- The next digit that can be put into v (whose digits are all right):
-- { cell, digit, kind, unit, after }, after being the hardest kind of step
-- needed first, if any.
function logic.hint(v)
  local s, after, level = logic.start(v), nil, 0
  while true do
    local step = logic.step(s)
    if not step then return nil end
    if step.cell then
      step.after = after
      return step
    end
    if step.level > level then after, level = step.kind, step.level end
    logic.apply(s, step)
  end
end

return logic
