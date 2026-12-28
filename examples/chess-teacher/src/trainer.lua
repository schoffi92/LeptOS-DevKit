-- trainer.lua: what happens in a lesson, without any drawing: practising and
-- testing a line, reviewing cards, and playing out an ending.
--
-- All sessions have: pos (the position), side (0 or 8: the learner's),
-- try(m): the learner's move, reply(): the computer's (nil: nothing to do
-- or still thinking), hint(), done, and mistakes.
-- try() gives { kind = "right", "also", "wrong", "illegal", text = why }.

local chess = require "chess"
local endgame = require "endgame"
local engine = require "engine"
local lessons = require "lessons"
local srs = require "srs"

local M = { MAX_REVIEW = 20 }
local _ = function(s) return s end
function M.translate(f) _ = f end

local function same(a, b) return a:gsub("[+#]", "") == b:gsub("[+#]", "") end

-- ---- Why is a move wrong? -------------------------------------------------
-- With perfect knowledge of the ending: "kept", or a text.
local function judge_ending(p, m)
    local before = endgame.probe(p)
    if type(before) ~= "number" then return nil end
    for _i, x in ipairs(endgame.moves(p) or {}) do
        if x.move == m then
            local v = x.value
            if before > 0 and v > 0 or before == 0 and v == 0 then return "kept", v - before end
            if before > 0 then
                p:make(m)
                local over = p:over()
                local text
                if over == "stalemate" then text = _"Stalemate! The other king has no move and is not in check: a draw."
                else
                    for _j, r in ipairs(p:moves()) do
                        if p.b[(r >> 7) & 127] ~= 0 then text = _"It loses the piece: the king just takes it." end
                    end
                end
                p:unmake()
                return text or _"That lets the win slip: with the best defence it is a draw now."
            end
            if before == 0 then return _"That loses: the draw is gone." end
            return "kept", 0                -- lost anyway
        end
    end
end

-- With the engine: does the move lose something at once?
local function judge_engine(p, m, best)
    local function score(x)
        p:make(x)
        local o = p:over()
        local v
        if o then v = o == "mate" and 30000 or 0
        else
            local r = engine.analyse(p, "look"):wait()
            v = -r.score
            if r.move then o = p:san(r.move) end
        end
        p:unmake()
        return v, o
    end
    local v, reply = score(m)
    local w = score(best)
    if v < -29000 and w > -29000 then return _"That allows mate: %s.":format(reply), v - w end
    if v < w - 150 and reply then return _"That costs material or the game: look at %s.":format(reply), v - w end
    return nil, v - w
end

local Session = {}
Session.__index = Session

local function answer(s, line, mv, right, played)
    if not s.store or s.answered[mv.card] ~= nil then return end
    s.answered[mv.card] = right
    local now = s.now()
    s.store:put_card(mv.card, srs.answer(s.store:card(mv.card), right, now))
    s.store:answer { time = now, lesson = line.key, card = mv.card, right = right, played = played, wanted = mv[1] }
end

-- What to say about m where mv is wanted: kind, text.
local function look_at(s, line, mv, m)
    local p = s.pos
    if m == mv.m then return "right", mv[2] end
    local san = p:san(m)
    -- "#": every mate is as good as the one in the book
    if san:find("#", 1, true) then return "right", _"Mate too!" end
    for k, text in pairs(mv.alt or {}) do if same(k, san) then return "wrong", text end end
    local known = line.lesson.known[p.hash]
    if known and known[m] then return "also", _"That is right in another line: \"%s\". Here we practise a different move.":format(known[m].line.name) end
    local e, slower = judge_ending(p, m)
    if e == "kept" then
        return "also", slower > 0 and _"That works too, but takes longer. Look for the move of the lesson."
            or _"That works just as well. Look for the move of the lesson."
    elseif e then return "wrong", e end
    local text, loss = judge_engine(p, m, mv.m)
    -- From a game of the learner's: what is about as good is right too.
    if line.key == "own" and loss > -50 then return "also", _"Good too! I had thought of %s.":format(mv[1]) end
    return "wrong", text or _"Not a bad move perhaps, but not the one of this line. Try again, or ask for a hint."
end

-- ---- Practise and test ------------------------------------------------------
-- o: { store =, now = os.time, test = true }
function M.line(line, o)
    lessons.prepare(line.lesson)
    local s = setmetatable({ line = line, store = o.store, now = o.now or os.time, test = o.test, answered = {},
        ply = 1, tries = 0, right = 0, mistakes = 0, asked = 0, side = line.side == "w" and 0 or 8 }, Session)
    s.pos = lessons.position(line, 1)
    return s
end

function Session:wanted()
    local mv = self.line.moves[self.ply]
    if mv and mv.mine then return mv end
end

local function advance(s)
    s.pos:make(s.line.moves[s.ply].m)
    s.ply, s.tries = s.ply + 1, 0
    if s.ply > #s.line.moves then
        s.done = true
        s.percent = s.asked > 0 and (100 * s.right + s.asked // 2) // s.asked or 100
        if s.store then
            local l = s.store:lesson(s.line.key)
            if s.test then
                l.tests, l.last, l.best = l.tests + 1, s.percent, math.max(l.best or 0, s.percent)
            else l.practised = s.now() end
            s.store:put_lesson(s.line.key, l)
        end
    end
end

-- The other side's move in the line, if it is its turn.
function Session:reply()
    if self.done or self:wanted() then return nil end
    local mv = self.line.moves[self.ply]
    advance(self)
    return mv.m, mv
end

function Session:try(m)
    local mv = self:wanted()
    if not mv then return { kind = "illegal" } end
    local kind, text = look_at(self, self.line, mv, m)
    if self.test then
        -- No help and no second try. A move that is right too may be tried again.
        if kind == "also" then return { kind = kind, text = text } end
        self.asked = self.asked + 1
        if kind == "right" then self.right = self.right + 1 else self.mistakes = self.mistakes + 1 end
        answer(self, self.line, mv, kind == "right", self.pos:san(m))
        advance(self)
        return { kind = kind, text = kind == "wrong" and _"The move is %s.":format(mv[1]) or nil }
    end
    if kind == "right" then
        answer(self, self.line, mv, self.tries == 0, mv[1])
        advance(self)
    elseif kind == "wrong" then
        answer(self, self.line, mv, false, self.pos:san(m))
        self.tries, self.mistakes = self.tries + 1, self.mistakes + 1
    end
    return { kind = kind, text = text }
end

-- First the piece, then the move: { from =, to =, text = }. Not in a test.
function Session:hint()
    local mv = self:wanted()
    if not mv or self.test then return nil end
    self.tries = math.max(self.tries, 1) + (self.tries > 0 and 1 or 0)
    answer(self, self.line, mv, false, "?")
    local from, to = chess.from(mv.m), chess.to(mv.m)
    if self.tries < 2 then return { from = from, text = _"Move the marked piece." } end
    return { from = from, to = to, text = _"The move is %s.":format(mv[1]) }
end

-- ---- Reviews -------------------------------------------------------------------
local Review = {}
Review.__index = Review

function M.review(store, now)
    now = now or os.time
    local s = setmetatable({ store = store, now = now, answered = {}, queue = {}, at = 0, right = 0, mistakes = 0, tries = 0 }, Review)
    for _i, id in ipairs(store:due(now())) do
        if #s.queue >= M.MAX_REVIEW then break end
        if lessons.card(id) then s.queue[#s.queue + 1] = id end
    end
    s:next()
    return s
end

-- How many cards wait.
function M.due(store, now)
    local n = 0
    for _i, id in ipairs(store:due(now)) do if lessons.card(id) then n = n + 1 end end
    return n
end

function Review:next()
    self.at, self.tries, self.solved = self.at + 1, 0, false
    local id = self.queue[self.at]
    if not id then self.done = true; return end
    self.line, self.ply = lessons.card(id)
    self.pos = lessons.position(self.line, self.ply)
    self.side = self.pos.side
end
function Review:wanted() if not self.done and not self.solved then return self.line.moves[self.ply] end end
function Review:reply() end
function Review:try(m)
    local mv = self:wanted()
    if not mv then return { kind = "illegal" } end
    local kind, text = look_at(self, self.line, mv, m)
    -- Another line's move is a right answer to "what do you play here?"
    if kind == "also" then
        local known = self.line.lesson.known[self.pos.hash]
        if self.line.key == "own" then kind = "right" elseif known and known[m] then kind, text = "right", mv[2] end
    end
    if kind == "right" then
        if self.tries == 0 then self.right = self.right + 1 end
        answer(self, self.line, mv, self.tries == 0, mv[1])
        self.pos:make(m)
        self.solved = true
    elseif kind == "wrong" then
        answer(self, self.line, mv, false, self.pos:san(m))
        if self.tries == 0 then self.mistakes = self.mistakes + 1 end
        self.tries = self.tries + 1
    end
    return { kind = kind, text = text }
end
function Review:hint()
    if self.tries == 0 then self.mistakes = self.mistakes + 1 end
    return Session.hint(self)
end

-- ---- Playing out an ending ---------------------------------------------------
local Play = {}
Play.__index = Play
M.HOLD = 15                                 -- moves to hold a draw

function M.play(line, o)
    local s = setmetatable({ line = line, store = o.store, now = o.now or os.time, side = line.side == "w" and 0 or 8,
        mistakes = 0, moves = 0, random = o.random or math.random }, Play)
    s.pos = assert(chess.new(line.fen))
    return s
end

local function finish(s, won, text)
    s.done, s.won, s.text = true, won, text
    if s.store and won then
        local l = s.store:lesson(s.line.key)
        l.practised = s.now()
        s.store:put_lesson(s.line.key, l)
    end
end

local function check_end(s)
    local p, goal = s.pos, s.line.goal
    local over = p:over()
    if over == "mate" then
        local won = p.side ~= s.side
        finish(s, won, won and _"Mate! Well done." or _"You are mated. Try again.")
    elseif over then
        local names = { stalemate = _"Stalemate: a draw.", material = _"Nobody can mate any more: a draw.",
            repetition = _"The same position three times: a draw.", fifty = _"Fifty moves without progress: a draw." }
        finish(s, goal == "draw", names[over])
    elseif goal == "draw" and s.moves >= M.HOLD and p.side == s.side then
        finish(s, true, _"You have held the draw. Well done.")
    end
end

function Play:wanted() return not self.done and self.pos.side == self.side and {} or nil end

function Play:try(m)
    local p = self.pos
    if not self:wanted() then return { kind = "illegal" } end
    local san = p:san(m)
    local text, slower = judge_ending(p, m)
    local kind = "right"
    if text == "kept" then text = slower >= 6 and _"It still works, but there was a much shorter way." or nil
    elseif text then kind = "wrong"
    elseif not san:find("#", 1, true) then
        local best = engine.analyse(p, "think"):wait()
        if best.move and best.move ~= m then
            local why, loss = judge_engine(p, m, best.move)
            if loss < -250 then kind, text = "wrong", why or _"That lets the win slip." end
        end
    end
    if kind == "wrong" then
        self.mistakes = self.mistakes + 1
        return { kind = kind, text = text }         -- taken back
    end
    p:make(m)
    self.moves = self.moves + 1
    if m >> 14 & 7 >= 4 and self.line.goal == "promote" and p:over() ~= "stalemate" then
        -- Safe, or taken at once?
        local lost = false
        for _i, r in ipairs(p:moves()) do if chess.to(r) == chess.to(m) then lost = true end end
        if not lost then finish(self, true, _"A new queen: the rest you know. Well done.") end
    end
    if not self.done then check_end(self) end
    return { kind = "right", text = text }
end

-- The best defence; or, where it is a draw, the move that is hardest to meet.
local function table_reply(s)
    local p, list = s.pos, endgame.moves(s.pos)
    if not list or #list == 0 then return nil end
    if list[1].value ~= 0 then
        local n = 1
        while list[n + 1] and list[n + 1].value == list[1].value do n = n + 1 end
        return list[s.random(n)].move
    end
    local best, few = {}, 99
    for _i, x in ipairs(list) do
        if x.value == 0 then
            p:make(x.move)
            local ok = 0
            if p:over() then ok = 50 end
            for _j, r in ipairs(endgame.moves(p) or {}) do if r.value >= 0 then ok = ok + 1 end end
            if p:repeated() > 1 then ok = ok + 10 end
            p:unmake()
            if ok < few then best, few = {}, ok end
            if ok == few then best[#best + 1] = x.move end
        end
    end
    return best[s.random(#best)]
end

function Play:reply(wait)
    if self.done or self.pos.side == self.side then return nil end
    local m = table_reply(self)
    if not m then
        self.search = self.search or engine.analyse(self.pos, "reply")
        local r = wait and self.search:wait() or self.search:poll()
        if not r then return nil end
        self.search, m = nil, r.move
    end
    self.pos:make(m)
    check_end(self)
    return m
end

function Play:hint()
    if not self:wanted() then return nil end
    self.mistakes = self.mistakes + 1
    local list = endgame.moves(self.pos)
    local m = list and list[1] and list[1].move or engine.analyse(self.pos, "reply"):wait().move
    return { from = chess.from(m), to = chess.to(m), text = _"A good move is %s.":format(self.pos:san(m)) }
end

return M
