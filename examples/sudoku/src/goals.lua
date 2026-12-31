-- goals: which achievements a solved puzzle earns (achievements.json
-- declares them). r: the round; about: solved = puzzles solved in all,
-- days = days in a row with one, board = results on this level's
-- scoreboard, hour = of the day, 0..23. A list of { id [, how far] }.
local goals = {}

function goals.earned(r, about)
  local out = {}
  local function give(id, far) out[#out + 1] = { id, far } end
  if not r:counts() then return out end         -- too many hints: practice
  local clean = r.mistakes == 0 and r.hints == 0
  local big = r.level == "medium" or r.level == "hard"
  give("first")
  give("century", about.solved)
  give("week", about.days)
  give("top_ten", about.board)
  if r.level == "medium" then give("medium") end
  if r.level == "hard" then give("hard") end
  if big and clean then give("flawless") end
  if big and not r.noted and r.hints == 0 then give("by_heart") end
  if r.hints == 0 then
    if r.level == "mini" and r.time < 60 then give("mini_minute") end
    if r.level == "easy" and r.time < 300 then give("quick") end
    if r.level == "medium" and r.time < 600 then give("express") end
    if r.level == "hard" and r.time < 1200 then give("lightning") end
  end
  if r.pad_only then give("couch") end
  if about.hour < 4 then give("night_owl") end
  if r.undone >= 30 then give("second_thoughts") end
  return out
end

-- Days in a row: day is today's number, last the one of the last solved
-- puzzle, days how many it was then.
function goals.streak(day, last, days)
  if day == last then return math.max(1, days) end
  return day == last + 1 and days + 1 or 1
end

return goals
