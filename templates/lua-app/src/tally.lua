-- tally: the count, its best, and what is saved of them. No window here,
-- so tests/tally_test.lua can try every part of it.
local tally = {}
tally.__index = tally

-- A tally from what save() gave last time (or nothing: from 0).
function tally.new(saved)
    saved = saved or {}
    return setmetatable({ count = saved.count or 0, best = saved.best or 0 }, tally)
end

function tally:add(n)
    self.count = self.count + (n or 1)
    if self.count > self.best then self.best = self.count end
end

function tally:reset()
    self.count = 0
end

function tally:save()
    return { count = self.count, best = self.best }
end

return tally
