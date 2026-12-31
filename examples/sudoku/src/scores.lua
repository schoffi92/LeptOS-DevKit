-- scores: the points of a solved puzzle, and the scoreboard: the ten best
-- results of each level, in a text file, a line for each.
local scores = { SIZE = 10, NAME = 14 }

-- What a level gives, and the time (s) under which there is a bonus.
local base = { mini = { 300, 180 }, easy = { 1000, 600 }, medium = { 2000, 1200 }, hard = { 4000, 2400 } }

-- Up to twice the level's points for speed; a mistake costs a twentieth, a
-- hint a tenth; a tenth is left in any case.
function scores.points(level, time, mistakes, hints)
  local b, par = base[level][1], base[level][2]
  local bonus = b * math.max(0, par - math.floor(time)) // par
  return math.max(b // 10, b + bonus - mistakes * b // 20 - hints * b // 10)
end

function scores.name(s)                 -- as it can be kept and shown
  s = tostring(s or ""):gsub("%c", " "):gsub("^%s+", ""):gsub("%s+$", "")
  if not utf8.len(s) then return "" end
  local cut = utf8.offset(s, scores.NAME + 1)
  return ((cut and s:sub(1, cut - 1) or s):gsub("%s+$", ""))
end

local function better(a, b)
  if a.points ~= b.points then return a.points > b.points end
  return a.time < b.time
end

-- text: what save() gave, or nil. Lines that are not whole are left out.
function scores.load(text)
  local t = {}
  for level in pairs(base) do t[level] = {} end
  for line in (text or ""):gmatch("[^\n]+") do
    local level, p, time, m, h, date, name = line:match("^(%l+)\t(%d+)\t(%d+)\t(%d+)\t(%d+)\t(%d+)\t([^\t]*)$")
    if level and t[level] and #p < 8 and #time < 8 and #m < 8 and #h < 8 and #date < 12 then
      table.insert(t[level], { points = tonumber(p), time = tonumber(time), mistakes = tonumber(m), hints = tonumber(h),
                               date = tonumber(date), name = scores.name(name) })
    end
  end
  for _, list in pairs(t) do
    table.sort(list, better)
    while #list > scores.SIZE do table.remove(list) end
  end
  return t
end

function scores.save(t)
  local out = {}
  for level in pairs(base) do
    for _, e in ipairs(t[level]) do
      out[#out + 1] = table.concat({ level, e.points, e.time, e.mistakes, e.hints, e.date, scores.name(e.name) }, "\t")
    end
  end
  table.sort(out)
  return table.concat(out, "\n") .. "\n"
end

-- Adds entry e; its place, or nil if it is not among the best.
function scores.add(t, level, e)
  local list = t[level]
  local at = #list + 1
  while at > 1 and better(e, list[at - 1]) do at = at - 1 end
  if at > scores.SIZE then return nil end
  table.insert(list, at, e)
  list[scores.SIZE + 1] = nil
  return at
end

return scores
