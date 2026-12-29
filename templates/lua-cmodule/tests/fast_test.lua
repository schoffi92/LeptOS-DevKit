-- fast_test: csrc/fast.c's tests: make test runs them in the simulator,
-- with the module built for this PC. On LeptOS, in the installed pack:
--   lua --test /apps/myapp
local test = require "test"
local fast = require "fast"

test.case("sum adds up a list", function()
    test.eq(fast.sum({ 1, 2, 3, 4 }), 10)
    test.eq(fast.sum({}), 0)
end)

test.case("sum refuses what is not a number", function()
    test.raises(function() fast.sum({ 1, "x" }) end, "item 2 is not a number")
end)

test.case("clamp", function()
    test.eq(fast.clamp(5, 0, 3), 3)
    test.eq(fast.clamp(-1, 0, 3), 0)
    test.eq(fast.clamp(2, 0, 3), 2)
    test.raises(function() fast.clamp(1, 3, 0) end, "hi is below lo")
end)
