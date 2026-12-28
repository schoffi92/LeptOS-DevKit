-- srs.lua: when a position comes back for review. A right answer moves its
-- card to the next box, a wrong one back to the start.

local M = { DAYS = { 1, 3, 7, 16, 35, 90 } }
local DAY = 86400

-- The card after an answer; card may be nil. `learnt`: known at first sight.
function M.answer(card, right, now)
    card = card or { box = 0, seen = 0, wrong = 0 }
    local early = card.due and card.box > 0 and now < card.due
    local box = card.box
    if not right then box = 0
    elseif not early then box = math.min(box + 1, #M.DAYS) end
    local due = card.due
    -- Practising a card before its day does not push it further away.
    if not right then due = now                             -- again today
    elseif not early then due = now + M.DAYS[box] * DAY end
    return { box = box, due = due, seen = card.seen + 1, wrong = card.wrong + (right and 0 or 1) }
end

return M
