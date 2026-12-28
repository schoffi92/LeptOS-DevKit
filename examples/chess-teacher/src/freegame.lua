-- freegame.lua: a free game against the computer, and what to learn from it.

local chess = require "chess"
local engine = require "engine"
local lessons = require "lessons"

local M = {}
local Game = {}
Game.__index = Game

-- o: { side = "w" or "b", level = 1..5, opening = a lesson or nil, random = }
function M.new(o)
    local g = setmetatable({ pos = chess.new(), side = o.side == "b" and 8 or 0, level = o.level, sans = {}, moves = {},
        random = o.random or math.random, book = {} }, Game)
    g.seed = g.random(1 << 30)
    if o.opening then
        g.opening = o.opening.id
        lessons.prepare(o.opening)
        for _, line in ipairs(o.opening.lines) do
            -- Traps teach what not to play: their moves are not for the computer
            if not line.trap then
                local p = chess.new(line.fen)
                for _, mv in ipairs(line.moves) do
                    local b = g.book[p.hash] or {}
                    g.book[p.hash] = b
                    b[#b + 1] = mv.m
                    p:make(mv.m)
                end
            end
        end
    end
    return g
end

local function played(g, m)
    g.sans[#g.sans + 1] = g.pos:san(m)
    g.moves[#g.moves + 1] = m
    g.pos:make(m)
    local over = g.pos:over()
    if over then
        g.done, g.over = true, over
        g.result = over ~= "mate" and "1/2-1/2" or g.pos.side == 0 and "0-1" or "1-0"
    end
end

function Game:wanted() return not self.done and self.pos.side == self.side and {} or nil end

function Game:try(m)
    if not self:wanted() then return { kind = "illegal" } end
    played(self, m)
    return { kind = "right" }
end

-- The computer's move, or nil while it thinks (or has nothing to do).
function Game:reply(wait)
    if self.done or self.pos.side == self.side then return nil end
    local b = self.book[self.pos.hash]
    local m
    if b then m = b[self.random(#b)]
    else
        self.search = self.search or engine.play(self.pos, self.level, self.seed)
        local r = wait and self.search:wait() or self.search:poll()
        if not r then return nil end
        self.search, m = nil, r.move
    end
    played(self, m)
    return m
end

function Game:hint()
    if not self:wanted() then return nil end
    local m = engine.analyse(self.pos, "think"):wait().move
    return m and { from = chess.from(m), to = chess.to(m), san = self.pos:san(m) }
end

local function drop(g)
    if g.search then g.search:close(); g.search = nil end
end

-- Take back up to the learner's last move.
function Game:undo()
    drop(self)
    local n = 0
    repeat
        if self.pos.n == 0 then break end
        self.pos:unmake()
        self.sans[#self.sans], self.moves[#self.moves] = nil, nil
        n = n + 1
    until self.pos.side == self.side
    -- Playing Black: the computer's first move stays gone only for a moment.
    self.done, self.over, self.result = nil, nil, nil
    return n
end

function Game:resign()
    drop(self)
    if self.done then return end
    self.done, self.over, self.result = true, "resign", self.side == 0 and "0-1" or "1-0"
end

function Game:record(now)
    return { time = now, side = self.side == 0 and "w" or "b", level = self.level, result = self.result,
        opening = self.opening, moves = table.concat(self.sans, " ") }
end

-- ---- Looking back ------------------------------------------------------------
-- step() a little at a time until it is true; then list has the learner's
-- biggest mistakes: { fen, ply, played, best, loss = centipawns, text }.
local Look = {}
Look.__index = Look
M.WORST = 3

function M.look(g)
    local l = setmetatable({ g = g, pos = chess.new(), at = 0, list = {}, total = #g.moves }, Look)
    return l
end

local function clip(v) return math.max(-1000, math.min(1000, v)) end

function Look:step(wait)
    if self.done then return true end
    if self.search then
        local r = wait and self.search:wait() or self.search:poll()
        if not r then return false end
        self.search = nil
        local m = self.g.moves[self.at]
        if not self.best then
            -- r: the best move before the learner's
            self.best = r
            local taught = lessons.move_for(self.pos)
            if taught then r.move = taught end
            if r.move == m or not r.move then self.pos:make(m)
            else
                self.fen, self.bsan, self.psan = self.pos:fen(), self.pos:san(r.move), self.pos:san(m)
                self.pos:make(m)
                local over = self.pos:over()
                if over then self:note(over == "mate" and 30000 or 0)
                else self.search = engine.analyse(self.pos, "think"); return false end
            end
        else self:note(-r.score) end
        self.best = nil
    end
    self.at = self.at + 1
    local m = self.g.moves[self.at]
    if not m then
        table.sort(self.list, function(a, b) if a.loss ~= b.loss then return a.loss > b.loss end; return a.ply < b.ply end)
        for i = #self.list, M.WORST + 1, -1 do self.list[i] = nil end
        self.done = true
        return true
    end
    if self.pos.side == self.g.side then self.search = engine.analyse(self.pos, "think")
    else self.pos:make(m) end
    return false
end

function Look:note(got)
    local loss = clip(self.best.score) - clip(got)
    if loss >= 100 then
        self.list[#self.list + 1] = { fen = self.fen, ply = self.at, played = self.psan, best = self.bsan, loss = loss }
    end
end

function Look:close() if self.search then self.search:close(); self.search = nil end end

return M
