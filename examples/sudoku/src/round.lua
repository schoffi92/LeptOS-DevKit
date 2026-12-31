-- round: one puzzle being played: what is written in it, the notes, undo,
-- mistakes, hints, the time; and how it is saved. No drawing here.
local grid = require "grid"
local logic = require "logic"

local Round = {}
Round.__index = Round
local round = { MAX_HINTS = 5 }         -- with more, the puzzle is practice

local UNDO = 500

-- marks: wrong digits are shown (and counted) at once; otherwise only a
-- full grid that is wrong counts, once.
function round.new(level, givens, solution, marks)
  local r = setmetatable({ level = level, givens = givens, solution = solution, marks = marks ~= false,
    g = grid.of(givens), v = grid.copy(givens), notes = {}, hinted = {}, time = 0, mistakes = 0, hints = 0, undone = 0,
    noted = false, pad_only = true, done = false, past = {}, future = {} }, Round)
  for c = 1, r.g.cells do r.notes[c] = 0 end
  return r
end

function Round:given(c) return self.givens[c] ~= 0 end
function Round:wrong(c) return self.v[c] ~= 0 and self.v[c] ~= self.solution[c] end
function Round:counts() return self.hints <= round.MAX_HINTS end

-- How many of digit d are still to be written.
function Round:left(d)
  local n = self.g.n
  for c = 1, self.g.cells do if self.v[c] == d then n = n - 1 end end
  return math.max(0, n)
end

function Round:filled()
  local n = 0
  for c = 1, self.g.cells do if self.v[c] ~= 0 then n = n + 1 end end
  return n
end

function Round:remember()
  self.past[#self.past + 1] = { v = grid.copy(self.v), notes = grid.copy(self.notes) }
  if #self.past > UNDO then table.remove(self.past, 1) end
  self.future = {}
end

local function swap(self, from, to)
  local was = table.remove(from)
  if not was then return false end
  to[#to + 1] = { v = self.v, notes = self.notes }
  self.v, self.notes = was.v, was.notes
  return true
end

function Round:undo()
  if self.done or not swap(self, self.past, self.future) then return false end
  self.undone = self.undone + 1
  return true
end

function Round:redo()
  return not self.done and swap(self, self.future, self.past)
end

-- The rows, columns and boxes of c that are now full and right.
function Round:finished_units(c)
  local out, g = {}, self.g
  for _, u in ipairs { g.row[c], g.n + g.col[c], 2 * g.n + g.box[c] } do
    local ok = true
    for _, x in ipairs(g.units[u]) do ok = ok and self.v[x] == self.solution[x] end
    if ok then out[#out + 1] = u end
  end
  return out
end

-- Write d into c (the digit that is there already: take it away). nil if
-- nothing changed, else { wrong =, units =, done =, full = }: full when the
-- grid is full and something in it is wrong. tidy: d goes from the notes of
-- the cells that c sees.
function Round:put(c, d, tidy)
  if self.done or self:given(c) or d < 1 or d > self.g.n then return nil end
  if self.hinted[c] and self.v[c] == self.solution[c] then return nil end
  if self.v[c] == d then return self:erase(c) end
  self:remember()
  self.v[c], self.notes[c] = d, 0
  local out = { units = {} }
  if d ~= self.solution[c] then
    if self.marks then
      out.wrong = true
      self.mistakes = self.mistakes + 1
    end
  else
    out.units = self:finished_units(c)
  end
  if tidy and not out.wrong then
    for _, p in ipairs(self.g.peers[c]) do self.notes[p] = self.notes[p] & ~grid.bit[d] end
  end
  if self:filled() == self.g.cells then
    out.done = true
    for x = 1, self.g.cells do out.done = out.done and not self:wrong(x) end
    if out.done then
      self.done = true
    else
      out.full = true
      if not self.marks then self.mistakes = self.mistakes + 1 end
    end
  end
  return out
end

function Round:erase(c)
  if self.done or self:given(c) or (self.v[c] == 0 and self.notes[c] == 0) then return nil end
  if self.hinted[c] and self.v[c] == self.solution[c] then return nil end
  self:remember()
  self.v[c], self.notes[c] = 0, 0
  return { units = {} }
end

function Round:note(c, d)
  if self.done or self.v[c] ~= 0 or d < 1 or d > self.g.n then return nil end
  self:remember()
  self.notes[c] = self.notes[c] ~ grid.bit[d]
  self.noted = true
  return { units = {} }
end

-- Every digit that the rules still allow, as notes in every empty cell.
function Round:note_all()
  if self.done then return nil end
  self:remember()
  self.notes = grid.candidates(self.v)
  self.noted = true
  return { units = {} }
end

-- The next step: { cell =, digit =, kind =, unit =, after = } (logic.hint),
-- or { cell =, kind = "wrong" } for a digit that has to go first. Counted as
-- one hint; take(hint) writes it.
function Round:hint()
  if self.done then return nil end
  self.hints = self.hints + 1
  for c = 1, self.g.cells do
    if self:wrong(c) then return { cell = c, kind = "wrong" } end
  end
  return logic.hint(self.v)
end

function Round:take(h, tidy)
  if h.kind == "wrong" then return self:erase(h.cell) end
  if self.v[h.cell] == h.digit then return nil end
  local out = self:put(h.cell, h.digit, tidy)
  if out then self.hinted[h.cell] = true end
  return out
end

-- ---- Saved ------------------------------------------------------------------

local function flag(b) return b and "1" or "0" end

function Round:save()
  local notes, hinted = {}, {}
  for c = 1, self.g.cells do
    notes[c] = ("%03x"):format(self.notes[c])
    hinted[c] = flag(self.hinted[c])
  end
  return table.concat({ "sudoku 1", "level " .. self.level, "givens " .. grid.format(self.givens),
    "values " .. grid.format(self.v), "notes " .. table.concat(notes), "hinted " .. table.concat(hinted),
    "time " .. math.floor(self.time), "mistakes " .. self.mistakes, "hints " .. self.hints,
    "undone " .. self.undone, "noted " .. flag(self.noted), "pad " .. flag(self.pad_only),
    "marks " .. flag(self.marks), "end" }, "\n") .. "\n"
end

-- From the text of save(), or nil if it is damaged: a file can be cut off,
-- or edited. The solution is worked out again.
function round.load(text)
  if type(text) ~= "string" or not text:find("^sudoku 1\n") or not text:find("\nend\n$") then return nil end
  local f = {}
  for k, v in text:gmatch("(%l+) ([^\n]*)\n") do f[k] = v end
  local givens, v = grid.parse(f.givens), grid.parse(f.values)
  if not givens or not v or #v ~= #givens or not f.level or not f.level:find("^%l+$") then return nil end
  local n, solution = grid.solve(givens, 2)
  if n ~= 1 then return nil end
  local r = round.new(f.level, givens, solution, f.marks ~= "0")
  if #(f.notes or "") ~= 3 * r.g.cells or f.notes:find("%X") or #(f.hinted or "") ~= r.g.cells then return nil end
  for c = 1, r.g.cells do
    if givens[c] ~= 0 and v[c] ~= givens[c] then return nil end
    r.v[c] = v[c]
    r.notes[c] = v[c] == 0 and tonumber(f.notes:sub(3 * c - 2, 3 * c), 16) & r.g.all or 0
    r.hinted[c] = f.hinted:sub(c, c) == "1" or nil
  end
  for _, k in ipairs { "time", "mistakes", "hints", "undone" } do
    local x = (f[k] or ""):find("^%d+$") and #f[k] < 10 and tonumber(f[k])
    if not x then return nil end
    r[k] = x
  end
  r.noted, r.pad_only = f.noted == "1", f.pad == "1"
  local whole = true
  for c = 1, r.g.cells do whole = whole and r.v[c] == solution[c] end
  if whole then return nil end                  -- finished: nothing to go on with
  return r
end

return round
