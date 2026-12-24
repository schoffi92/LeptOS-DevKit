-- tally_test: src/tally.lua's unit tests (make test; on LeptOS:
-- lua --test /apps/myapp). Each test.case runs on its own; a failure says
-- the line and what differed (devkit lua/lua_api.md, "test").
local test = require "test"
local tally = require "tally"

test.case("a new tally starts at 0", function()
    local t = tally.new()
    test.eq(t:save(), { count = 0, best = 0 })
end)

test.case("adding raises the best", function()
    local t = tally.new()
    t:add()
    t:add(4)
    test.eq(t.count, 5)
    test.eq(t.best, 5)
end)

test.case("a reset keeps the best", function()
    local t = tally.new({ count = 3, best = 7 })
    t:reset()
    test.eq(t:save(), { count = 0, best = 7 })
end)
