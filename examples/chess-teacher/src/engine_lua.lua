-- engine_lua.lua: the computer opponent in Lua, for where the C module
-- chesscore cannot be loaded (the simulator). The same evaluation and the
-- same interface (csrc/chesscore.c), but far slower, so it sees less.
-- The search is a coroutine that poll() lets run for a moment.

local chess = require "chess"
local M = { _VERSION = "1.0" }

local VALUE = { 100, 320, 330, 500, 900, 0, [0] = 0 }
local CENTRE = { [0] = 0, 1, 2, 3, 3, 2, 1, 0 }
local MATE, MAXPLY = 30000, 40
local abs = math.abs

function M.eval(p)
    local b, score, pieces, bishops = p.b, { [0] = 0, 0 }, { [0] = 0, 0 }, { [0] = 0, 0 }
    local pawns = { [0] = { 0, 0, 0, 0, 0, 0, 0, 0, [0] = 0, [9] = 0 }, { 0, 0, 0, 0, 0, 0, 0, 0, [0] = 0, [9] = 0 } }
    local list, n = {}, 0
    for r = 0, 0x70, 16 do
        for s = r, r + 7 do
            local x = b[s]
            if x ~= 0 then
                n = n + 1; list[n] = s
                local c, k = x >> 3, x & 7
                if k == 1 then pawns[c][(s & 7) + 1] = pawns[c][(s & 7) + 1] + 1
                elseif k ~= 6 then pieces[c] = pieces[c] + VALUE[k] end
                if k == 3 then bishops[c] = bishops[c] + 1 end
            end
        end
    end
    local late = pieces[0] + pieces[1] <= 2600
    for i = 1, n do
        local s = list[i]
        local x = b[s]
        local c, k, f = x >> 3, x & 7, s & 7
        local r = c == 1 and 7 - (s >> 4) or s >> 4
        local mid, v = CENTRE[f] + CENTRE[r], VALUE[k]
        if k == 1 then
            v = v + r * (late and 8 or 3) + (CENTRE[f] == 3 and r * 6 or 0)
            if pawns[c][f + 1] > 1 then v = v - 12 end
            if pawns[c][f] == 0 and pawns[c][f + 2] == 0 then v = v - 12 end
            local up, foe = c == 1 and -16 or 16, c == 1 and 1 or 9
            local t, passed = s + up, true
            while t & 0x88 == 0 and passed do
                if b[t] == foe or (t - 1) & 0x88 == 0 and b[t - 1] == foe or (t + 1) & 0x88 == 0 and b[t + 1] == foe then
                    passed = false
                end
                t = t + up
            end
            if passed then v = v + r * r * (late and 5 or 2) end
        elseif k == 2 then v = v + mid * 8 - 20 - (r == 0 and 10 or 0)
        elseif k == 3 then v = v + mid * 4 - (r == 0 and 12 or 0)
        elseif k == 4 then
            if r == 6 then v = v + 15 end
            if pawns[c][f + 1] == 0 then v = v + (pawns[1 - c][f + 1] > 0 and 10 or 20) end
        elseif k == 5 then v = v + mid * 2
        elseif late then v = v + mid * 8
        else
            v = v + (r == 0 and ((f == 6 or f <= 2) and 30 or f == 7 and 20 or 0) or -20 * r)
            for d = -1, 1 do
                local t = s + (c == 1 and -16 or 16) + d
                if t & 0x88 == 0 and b[t] == 1 + (c << 3) then v = v + 10 end
            end
        end
        score[c] = score[c] + v
    end
    for c = 0, 1 do
        if bishops[c] > 1 then score[c] = score[c] + 30 end
        if pieces[1 - c] == 0 and pieces[c] >= 500 then
            local none = true
            for f = 1, 8 do if pawns[1 - c][f] > 0 then none = false end end
            if none then
                local k, o = p.king[(1 - c) << 3], p.king[c << 3]
                score[c] = score[c] + 20 * (6 - CENTRE[k & 7] - CENTRE[k >> 4])
                    + 8 * (14 - abs((k & 7) - (o & 7)) - abs((k >> 4) - (o >> 4)))
            end
        end
    end
    local v = score[0] - score[1]
    return (p.side == 8 and -v or v) + 8
end

local Search = {}
Search.__index = Search

local function leaf(s)
    local v = M.eval(s.p)
    if s.noise > 0 then
        local h = (s.p.hash ~ s.seed) * -7046029254386353131
        v = v + (h >> 40) % (2 * s.noise + 1) - s.noise
    end
    return v
end

local function tick(s)
    s.nodes = s.nodes + 1
    if s.nodes & 63 == 0 then
        coroutine.yield()
        if s.ms > 0 and (os.clock() - s.start) * 1000 >= s.ms then s.stopped = true end
    end
    if s.max_nodes > 0 and s.nodes >= s.max_nodes then s.stopped = true end
    if s.stopped and s.depth > 0 then error(s, 0) end
end

local function sorted(s, list, n, first, ply)
    local b, key = s.p.b, {}
    local k1 = s.killer[ply]
    for i = 1, n do
        local m = list[i]
        local cap, pr = b[(m >> 7) & 127] & 7, (m >> 14) & 7
        if m >> 17 == 1 then cap = 1 end
        key[m] = m == first and 1e7 or (cap > 0 or pr > 0) and 1e6 + VALUE[cap] * 16 + VALUE[pr] * 16 - (b[m & 127] & 7)
            or m == k1 and 9e5 or s.hist[(m & 127) << 7 | (m >> 7) & 127] or 0
    end
    table.sort(list, function(x, y)
        if key[x] ~= key[y] then return key[x] > key[y] end
        return x < y
    end)
    return list
end

local function quiet(s, alpha, beta, ply)
    tick(s)
    local p = s.p
    local v = leaf(s)
    if v >= beta or ply >= MAXPLY then return v end
    if v > alpha then alpha = v end
    local list, n = p:pseudo(true)
    for _, m in ipairs(sorted(s, list, n, nil, ply)) do
        local cap = m >> 17 == 1 and 1 or p.b[(m >> 7) & 127] & 7
        if v + VALUE[cap] + VALUE[(m >> 14) & 7] + 200 >= alpha and p:make(m) then
            local w = -quiet(s, -beta, -alpha, ply + 1)
            p:unmake()
            if w > v then v = w end
            if w > alpha then alpha = w end
            if alpha >= beta then break end
        end
    end
    return v
end

local function alphabeta(s, depth, alpha, beta, ply)
    local p = s.p
    local check = p:in_check()
    if check then depth = depth + 1 end
    if ply > 0 and (p.half >= 100 or p:repeated() > 1 or s.past[p.hash]) then return 0 end
    if depth <= 0 or ply >= MAXPLY then return quiet(s, alpha, beta, ply) end
    tick(s)
    local t, first = s.tt[p.hash], nil
    if t then
        first = t[1]
        local v = t[2]
        if v > MATE - 1000 then v = v - ply elseif v < 1000 - MATE then v = v + ply end
        if ply > 0 and t[3] >= depth and (t[4] == 0 or t[4] == 1 and v >= beta or t[4] == 2 and v <= alpha) then return v end
    end
    if ply == 0 and s.best then first = s.best end
    local list, n = p:pseudo()
    local best, bm, legal, a0 = -MATE - 1, nil, 0, alpha
    for _, m in ipairs(sorted(s, list, n, first, ply)) do
        local calm = p.b[(m >> 7) & 127] == 0 and m >> 14 == 0
        if p:make(m) then
            legal = legal + 1
            local v
            if legal == 1 then v = -alphabeta(s, depth - 1, -beta, -alpha, ply + 1)
            else
                v = -alphabeta(s, depth - 1, -alpha - 1, -alpha, ply + 1)
                if v > alpha and v < beta then v = -alphabeta(s, depth - 1, -beta, -alpha, ply + 1) end
            end
            p:unmake()
            if v > best then
                best, bm = v, m
                if ply == 0 then s.best, s.score = m, v end
            end
            if v > alpha then alpha = v end
            if alpha >= beta then
                if calm then
                    s.killer[ply] = m
                    local h = (m & 127) << 7 | (m >> 7) & 127
                    s.hist[h] = (s.hist[h] or 0) + depth * depth
                end
                break
            end
        end
    end
    if legal == 0 then return check and ply - MATE or 0 end
    local v = best
    if v > MATE - 1000 then v = v + ply elseif v < 1000 - MATE then v = v - ply end
    s.tt[p.hash] = { bm, v, depth, best >= beta and 1 or best > a0 and 0 or 2 }
    return best
end

function M.search(fen, o)
    o = o or {}
    local p = assert(chess.new(fen))
    local s = setmetatable({ p = p, fen = fen, ms = o.ms or 0, max_nodes = o.nodes or 0, noise = o.noise or 0,
        seed = o.seed or 1, nodes = 0, depth = 0, score = 0, killer = {}, hist = {}, tt = {}, past = {} }, Search)
    s.max_depth = math.min(o.depth or (s.ms > 0 or s.max_nodes > 0) and 40 or 3, 40)
    for _, h in ipairs(o.past or {}) do s.past[h] = true end
    local legal = p:moves()
    s.co = coroutine.create(function()
        s.start = os.clock()
        if #legal == 0 then return end
        for d = 1, s.max_depth do
            alphabeta(s, d, -MATE - 1, MATE + 1, 0)
            s.depth = d
            if abs(s.score) > MATE - 1000 and MATE - abs(s.score) <= d or s.stopped then break end
            if #legal == 1 and s.ms > 0 and d >= 2 then break end
        end
    end)
    return s
end

local function result(s)
    if s.result then return s.result end
    local pv, q = {}, chess.new(s.fen)
    local m = s.best
    while m and #pv < 12 do
        local ok = false
        for _, x in ipairs(q:moves()) do if x == m then ok = true end end
        if not ok then break end
        pv[#pv + 1] = m
        q:make(m)
        m = s.tt[q.hash] and s.tt[q.hash][1]
    end
    s.result = { move = s.best, score = s.score, depth = s.depth, nodes = s.nodes, pv = pv }
    s.tt = {}
    return s.result
end

local function step(s)
    if s.result then return true end
    local ok, e = coroutine.resume(s.co)
    if not ok and e ~= s then error(e, 0) end
    return coroutine.status(s.co) == "dead"
end

-- Thinks for up to `slice` ms (10), then gives the result if it is there.
function Search:poll(slice)
    local stop = os.clock() + (slice or 10) / 1000
    repeat if step(self) then return result(self) end until os.clock() >= stop
end
function Search:wait()
    while not step(self) do end
    return result(self)
end
function Search:stop() self.stopped = true end
function Search:close() self.stopped, self.tt = true, {} end

return M
