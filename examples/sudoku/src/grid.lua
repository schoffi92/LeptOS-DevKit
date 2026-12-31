-- grid: the rules of Sudoku, in two sizes: 9 x 9 with boxes of 3 x 3, and
-- the mini one, 6 x 6 with boxes 2 rows high and 3 columns wide. Cells are
-- numbered from 1, row by row; a grid is a list of digits, 0 for an empty
-- cell, and its length (81 or 36) says which size it is. A set of digits is
-- a bit mask: digit d is bit d - 1.
local grid = {}

grid.bit, grid.size, grid.digits = {}, {}, {}   -- d -> mask; mask -> how many, which
for d = 1, 9 do grid.bit[d] = 1 << (d - 1) end
for m = 0, 511 do
  local t = {}
  for d = 1, 9 do if m & grid.bit[d] ~= 0 then t[#t + 1] = d end end
  grid.size[m], grid.digits[m] = #t, t
end

-- A size: n digits, cells = n * n, all = the mask of every digit, high = the
-- rows of a box (each has 3 columns); row, col, box of a cell; units, 1..n
-- the rows, then n columns, then n boxes; peers, the cells that may not hold
-- the same digit, as a list, and sees, the same as a set.
local function shape(n)
  local g = { n = n, cells = n * n, all = (1 << n) - 1, high = n // 3,
              row = {}, col = {}, box = {}, units = {}, peers = {}, sees = {} }
  for u = 1, 3 * n do g.units[u] = {} end
  for c = 1, g.cells do
    local r, k = (c - 1) // n + 1, (c - 1) % n + 1
    local b = (r - 1) // g.high * (n // 3) + (k - 1) // 3 + 1
    g.row[c], g.col[c], g.box[c] = r, k, b
    for _, u in ipairs { r, n + k, 2 * n + b } do table.insert(g.units[u], c) end
  end
  for c = 1, g.cells do
    g.peers[c], g.sees[c] = {}, {}
    for o = 1, g.cells do
      if o ~= c and (g.row[o] == g.row[c] or g.col[o] == g.col[c] or g.box[o] == g.box[c]) then
        table.insert(g.peers[c], o)
        g.sees[c][o] = true
      end
    end
  end
  return g
end

local shapes = { [81] = shape(9), [36] = shape(6) }

function grid.of(v) return shapes[#v] end        -- the size of a grid
function grid.empty(n)
  local v = {}
  for c = 1, n * n do v[c] = 0 end
  return v
end
function grid.copy(v) return table.move(v, 1, #v, 1, {}) end

-- "53..7...." and so on: a digit for each cell, 0 or . for empty. nil if it
-- is not that.
function grid.parse(s)
  local g = type(s) == "string" and shapes[#s]
  if not g or s:find("[^0-9.]") then return nil end
  local v = {}
  for i = 1, #s do
    v[i] = tonumber(s:sub(i, i)) or 0
    if v[i] > g.n then return nil end
  end
  return v
end

function grid.format(v) return table.concat(v) end

-- What each empty cell may still hold, from its peers alone (0: it is filled).
function grid.candidates(v)
  local g, m = grid.of(v), {}
  for c = 1, #v do
    m[c] = 0
    if v[c] == 0 then
      local seen = 0
      for _, p in ipairs(g.peers[c]) do
        if v[p] ~= 0 then seen = seen | grid.bit[v[p]] end
      end
      m[c] = g.all & ~seen
    end
  end
  return m
end

-- The cells whose digit is there twice in a row, a column or a box.
function grid.conflicts(v)
  local g, bad = grid.of(v), {}
  for c = 1, #v do
    if v[c] ~= 0 then
      for _, p in ipairs(g.peers[c]) do
        if v[p] == v[c] then bad[c] = true break end
      end
    end
  end
  return bad
end

-- How many solutions there are, counting no further than limit, and the
-- first one. It tries the cell with the fewest digits left; random(n), if
-- given, chooses the order of the digits (that makes a random full grid).
function grid.solve(v, limit, random)
  local g = grid.of(v)
  local rows, cols, boxes, empty, all = {}, {}, {}, {}, g.all
  for i = 1, g.n do rows[i], cols[i], boxes[i] = 0, 0, 0 end
  local row, col, box, bit, size = g.row, g.col, g.box, grid.bit, grid.size
  local w = {}
  for c = 1, #v do
    local d = v[c]
    w[c] = d
    if d == 0 then
      empty[#empty + 1] = c
    else
      local b, r, k, x = bit[d], row[c], col[c], box[c]
      if (rows[r] | cols[k] | boxes[x]) & b ~= 0 then return 0 end
      rows[r], cols[k], boxes[x] = rows[r] | b, cols[k] | b, boxes[x] | b
    end
  end
  local found, first = 0, nil
  local function go(n)
    if n == 0 then
      found = found + 1
      first = first or grid.copy(w)
      return found >= limit
    end
    local at, best, mask = 0, 10, 0
    for i = 1, n do
      local c = empty[i]
      local m = all & ~(rows[row[c]] | cols[col[c]] | boxes[box[c]])
      local k = size[m]
      if k < best then
        at, best, mask = i, k, m
        if k < 2 then break end
      end
    end
    if best == 0 then return false end
    local c = empty[at]
    empty[at] = empty[n]
    local r, k, x = row[c], col[c], box[c]
    local list = grid.digits[mask]
    local from = random and random(#list) or 1
    for i = 0, #list - 1 do
      local d = list[(from + i - 1) % #list + 1]
      local b = bit[d]
      w[c], rows[r], cols[k], boxes[x] = d, rows[r] | b, cols[k] | b, boxes[x] | b
      local stop = go(n - 1)
      w[c], rows[r], cols[k], boxes[x] = 0, rows[r] & ~b, cols[k] & ~b, boxes[x] & ~b
      if stop then return true end
    end
    empty[at] = c
    return false
  end
  go(#empty)
  return found, first
end

return grid
