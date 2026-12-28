-- engine.lua: the computer opponent: chesscore (C) if it can be loaded,
-- else engine_lua, and how strong each level plays.

local ok, core = pcall(require, "chesscore")
if not ok then core = require "engine_lua" end

local M = { native = ok, search = core.search }

-- Seen by a beginner to a good club player. The Lua engine sees less in the
-- same time.
M.LEVELS = {
    { depth = 1, noise = 180, ms = 300 },
    { depth = 2, noise = 90, ms = 500 },
    { depth = 3, noise = 45, ms = 800 },
    { depth = 5, noise = 15, ms = 1200 },
    { ms = 2500 },
}

-- What the games says about a position so far, for repetitions.
function M.past(pos)
    local t = {}
    for i = math.max(1, pos.n - pos.half + 1), pos.n do t[#t + 1] = pos.stack[i][6] end
    return t
end

function M.play(pos, level, seed)
    local l = M.LEVELS[level]
    return core.search(pos:fen(), { depth = l.depth, noise = l.noise, ms = l.ms, seed = seed, past = M.past(pos) })
end

-- How long to think: a look at one move, a good move, the computer's reply
-- in an ending. Tests set nodes instead, to be the same on every machine.
M.BUDGET = ok and { look = { ms = 150 }, think = { ms = 300 }, reply = { ms = 700 } }
    or { look = { depth = 1, nodes = 3000 }, think = { depth = 3, ms = 500 }, reply = { depth = 3, ms = 700 } }

function M.analyse(pos, budget)
    local b = M.BUDGET[budget]
    return core.search(pos:fen(), { ms = b.ms, depth = b.depth, nodes = b.nodes, past = M.past(pos) })
end

return M
