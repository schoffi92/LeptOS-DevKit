local test = require "test"
local chess = require "chess"
local lessons = require "lessons"
local endgame = require "endgame"
local trainer = require "trainer"
local engine = require "engine"
local store_file = require "store_file"
local ok, app = pcall(require, "app")
endgame.load(ok and app.asset("assets/endings.bin") or "assets/endings.bin")
if not endgame.loaded() then endgame.load("/apps/chess-teacher/assets/endings.bin") end
lessons.load()
if engine.native then
    engine.BUDGET = { look = { nodes = 30000 }, think = { nodes = 100000 }, reply = { nodes = 200000 } }
end

local clock = 1800000000
local function now() return clock end
local function memory()
    return setmetatable({ d = { cards = {}, lessons = {}, mistakes = {}, games = {}, settings = {} } }, getmetatable(store_file.open("/nowhere")))
end
local function through(s, choose)
    local n = 0
    while not s.done and n < 200 do
        n = n + 1
        local mv = s:wanted()
        if mv then choose(s, mv) else s:reply(true) end
    end
    test.ok(s.done, "finished")
end

test.case("practising without a mistake", function()
    local st = memory()
    local s = trainer.line(lessons.line("italian/piano"), { store = st, now = now })
    through(s, function(s2, mv) test.eq(s2:try(mv.m).kind, "right") end)
    test.eq({ s.mistakes, st:lesson("italian/piano").practised, st:lesson("italian/piano").answers }, { 0, clock, 9 })
    test.eq(#st:due(clock), 0)
    test.eq(#st:due(clock + 86400), 9)
end)

test.case("a mistake: explained, counted once, and back today", function()
    local st = memory()
    local s = trainer.line(lessons.line("kings_gambit/declined"), { store = st, now = now })
    s:try(s:wanted().m); s:reply()
    test.eq(s:wanted()[1], "f4"); s:try(s:wanted().m); s:reply()
    local r = s:try(s.pos:parse("fxe5"))
    test.eq(r.kind, "wrong"); test.ok(r.text:find("trap"))
    test.eq(s:try(s.pos:parse("Nh3")).kind, "wrong")
    test.eq(s:wanted()[1], "Nf3", "still to be found")
    test.eq(s:try(s:wanted().m).kind, "right")
    test.eq(s.mistakes, 2)
    local id = lessons.line("kings_gambit/declined").moves[5].card
    test.eq(st:card(id), { box = 0, due = clock, seen = 1, wrong = 1 })
    test.eq(st:stats().mistakes[1].played, "fxe5")
end)

test.case("a losing move is explained by the engine", function()
    local s = trainer.line(lessons.line("italian/piano"), { store = memory(), now = now })
    s:try(s:wanted().m); s:reply(); s:try(s:wanted().m); s:reply()
    local r = s:try(s.pos:parse("Ba6"))
    test.eq(r.kind, "wrong"); test.ok(r.text:find("bxa6"), r.text)
end)

test.case("another line's move is no mistake", function()
    local st = memory()
    local s = trainer.line(lessons.line("italian/piano"), { store = st, now = now })
    for _ = 1, 3 do s:try(s:wanted().m); s:reply() end
    local r = s:try(s.pos:parse("b4"))
    test.eq(r.kind, "also"); test.ok(r.text:find("Evans"))
    test.eq(s.mistakes, 0)
end)

test.case("hints: the piece, then the move", function()
    local s = trainer.line(lessons.line("dragon/yugoslav"), { store = memory(), now = now })
    test.eq(s:wanted(), nil, "White begins")
    s:reply()
    local h = s:hint()
    test.eq({ h.from, h.to }, { chess.sq "c7" })
    h = s:hint()
    test.eq({ h.from, h.to }, { chess.sq "c7", chess.sq "c5" })
end)

test.case("a test: no hints, no second try, a percentage", function()
    local st = memory()
    local s = trainer.line(lessons.line("queen_mate/box"), { store = st, now = now, test = true })
    test.eq(s:hint(), nil)
    local n = 0
    through(s, function(s2, mv)
        n = n + 1
        local m = mv.m
        if n == 1 then m = s2.pos:parse("Qd4+") end     -- gives the queen away
        test.eq(s2:try(m).kind, n == 1 and "wrong" or "right")
    end)
    test.eq({ s.percent, s.asked }, { 86, 7 })
    local l = st:lesson("queen_mate/box")
    test.eq({ l.tests, l.best, l.last }, { 1, 86, 86 })
end)

test.case("reviews: what was wrong comes back, and goes when it is known", function()
    local st = memory()
    local s = trainer.line(lessons.line("vienna/trap"), { store = st, now = now })
    through(s, function(s2, mv)
        if mv[1] == "Qh5" and s2.mistakes == 0 then s2:try(s2.pos:parse("Nxe4")) end
        s2:try(mv.m)
    end)
    test.eq(trainer.due(st, clock), 1)
    local r = trainer.review(st, now)
    test.eq(r:wanted()[1], "Qh5")
    test.eq(r:try(r.pos:parse("a3")).kind, "wrong")
    test.eq(r:try(r:wanted().m).kind, "right")
    r:next(); test.ok(r.done)
    test.eq({ r.right, r.mistakes, trainer.due(st, clock) }, { 0, 1, 1 })
    r = trainer.review(st, now)
    r:try(r:wanted().m); r:next()
    test.eq({ r.right, r.mistakes, trainer.due(st, clock) }, { 1, 0, 0 })
    clock = clock + 86400
    test.eq(trainer.due(st, clock), 5)
    -- a position with several right answers takes any of them
    r = trainer.review(st, now)
    while not r.done do
        if r:wanted()[1] == "Bc4" then test.eq(r:try(r.pos:parse("f4")).kind, "right") else r:try(r:wanted().m) end
        r:next()
    end
    test.eq({ r.right, r.mistakes }, { 5, 0 })
    st:put_card("gone/line/3", { box = 1, due = 0, seen = 1, wrong = 0 })
    test.eq(trainer.due(st, clock), 0, "a card of a lesson that is gone")
end)

test.case("a shared move belongs to the first line that has it", function()
    test.eq(lessons.card("italian/piano/1").id, "piano")
end)

if engine.native then
    test.case("a review from a game takes any good move", function()
        local st = memory()
        st:put_card(lessons.own_card("4k3/8/8/3q4/4P3/2N5/8/4K3 w - - 0 1", "Nxd5"), { box = 0, due = 0, seen = 0, wrong = 0 })
        local r = trainer.review(st, now)
        test.eq(r:try(r.pos:parse("Kf2")).kind, "wrong")
        local s = r:try(r.pos:parse("exd5"))
        test.ok(s.kind == "right" or s.kind == "wrong")
        st:put_card(lessons.own_card(chess.START, "e4"), { box = 0, due = 0, seen = 0, wrong = 0 })
        r = trainer.review(st, now)
        while r.line and r.line.fen ~= chess.START do r:next() end
        test.eq(r:try(r.pos:parse("d4")).kind, "right")
    end)
end

test.case("every line can be walked through, and tested to 100 %", function()
    for _, l in ipairs(lessons.list) do
        for _, line in ipairs(l.lines) do
            if line.moves then
                local s = trainer.line(line, { now = now, test = true })
                through(s, function(s2, mv) s2:try(mv.m) end)
                test.eq(s.percent, 100, line.key)
            end
        end
    end
end)

test.case("playing out: mate with the queen and the rook, by following the hints", function()
    for _, k in ipairs { "queen_mate/play", "rook_mate/play", "king_pawn/play" } do
        local st = memory()
        local s = trainer.play(lessons.line(k), { store = st, now = now })
        through(s, function(s2)
            local h = s2:hint()
            for _, m in ipairs(s2.pos:moves()) do
                if chess.from(m) == h.from and chess.to(m) == h.to then test.eq(s2:try(m).kind, "right"); break end
            end
        end)
        test.ok(s.won, k .. ": " .. tostring(s.text))
        test.eq(st:lesson(k).practised, clock)
    end
end)

test.case("playing out: a draw thrown away is taken back, the right moves hold", function()
    local s = trainer.play(lessons.line("king_pawn/hold"), { now = now })
    test.eq(s:try(s.pos:parse("Kd8")).kind, "wrong")
    test.eq(s.pos.n, 0)
    through(s, function(s2) for _, x in ipairs(endgame.moves(s2.pos)) do if x.value == 0 then s2:try(x.move); break end end end)
    test.ok(s.won, s.text)
end)

test.case("playing out: stalemate and a lost queen are explained", function()
    local s = trainer.play({ side = "w", fen = "7k/8/5K2/8/8/8/6Q1/8 w - - 0 1", goal = "mate", key = "x" }, { now = now })
    test.ok(s:try(s.pos:parse("Qg6")).text:find("Stalemate"))
    s = trainer.play({ side = "w", fen = "8/8/3k4/8/8/8/8/K6Q w - - 0 1", goal = "mate", key = "x" }, { now = now })
    test.ok(s:try(s.pos:parse("Qd5+")).text:find("takes"))
    test.eq(s.mistakes, 1)
end)

if engine.native then
    test.case("playing out with the engine: two rooks, Lucena, Philidor", function()
        for _, k in ipairs { "two_rooks/play", "rook_endings/win", "rook_endings/hold" } do
            local s = trainer.play(lessons.line(k), { now = now })
            local wrong = 0
            through(s, function(s2)
                local h = s2:hint()
                for _, m in ipairs(s2.pos:moves()) do
                    if chess.from(m) == h.from and chess.to(m) == h.to then
                        if s2:try(m).kind == "wrong" then wrong = wrong + 1 end
                        break
                    end
                end
            end)
            test.ok(s.won, k .. ": " .. tostring(s.text) .. " " .. s.pos:fen())
            test.eq(wrong, 0, k)
        end
    end)
end
