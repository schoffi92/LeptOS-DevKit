local test = require "test"
local chess = require "chess"
local game = require "freegame"
local lessons = require "lessons"
local trainer = require "trainer"
local engine = require "engine"
lessons.load()
if engine.native then engine.BUDGET = { look = { nodes = 30000 }, think = { nodes = 50000 }, reply = { nodes = 50000 } }
else engine.BUDGET = { look = { nodes = 300 }, think = { depth = 2, nodes = 2000 }, reply = { nodes = 2000 } } end
local function first() return 1 end
local function play(g, san) test.eq(g:try(assert(g.pos:parse(san), san)).kind, "right") end

test.case("the computer follows the chosen opening", function()
    local g = game.new { side = "w", level = 1, opening = lessons.byid.italian, random = first }
    for _, x in ipairs { { "e4", "e5" }, { "Nf3", "Nc6" }, { "Bc4", "Bc5" }, { "c3", "Nf6" } } do
        play(g, x[1]); g:reply(true)
        test.eq(g.sans[#g.sans], x[2])
    end
    g = game.new { side = "b", level = 1, opening = lessons.byid.dragon, random = first }
    g:reply(true); test.eq(g.sans, { "e4" })
end)

test.case("taking back, giving up, the record", function()
    local g = game.new { side = "w", level = 1, random = first }
    play(g, "e4"); g:reply(true); play(g, "d4"); g:reply(true)
    test.eq(g:undo(), 2)
    test.eq({ #g.sans, g.pos.side }, { 2, 0 })
    test.ok(g:hint().san)
    g:resign()
    test.eq(g.result, "0-1")
    test.eq(g:record(5), { time = 5, side = "w", level = 1, result = "0-1", moves = table.concat(g.sans, " ") })
end)

test.case("looking back finds the blunder, and makes a review of it", function()
    local g = game.new { side = "w", level = 1 }
    for m in ("e4 e5 Qh5 Nc6 Qxe5+ Nxe5 d4 Ng6 Nf3 d6"):gmatch("%S+") do
        local x = assert(g.pos:parse(m))
        g.sans[#g.sans + 1], g.moves[#g.moves + 1] = m, x
        g.pos:make(x)
    end
    g:resign()
    local l = game.look(g)
    for _ = 1, 1000 do if l:step(true) then break end end
    test.ok(l.done)
    test.eq({ l.list[1].played, l.list[1].ply }, { "Qxe5+", 5 })
    test.ok(l.list[1].loss > 500)
    local x = l.list[1]
    local id = lessons.own_card(x.fen, x.best)
    local line, ply = lessons.card(id)
    test.eq({ line.key, ply, line.side }, { "own", 1, "w" })
    local cards = { [id] = { box = 0, due = 1, seen = 0, wrong = 0 } }
    local r = trainer.review({ due = function() return { id } end, card = function(_, i) return cards[i] end,
        put_card = function(_, i, c) cards[i] = c end, answer = function() end }, function() return 100 end)
    test.eq(r:try(r.pos:parse("Qxe5+")).kind, "wrong")
    test.eq(r:try(r:wanted().m).kind, "right")
    test.eq(lessons.card("own|rubbish|e4"), nil)
end)

test.case("looking back prefers what the lessons teach", function()
    local g = game.new { side = "w", level = 1 }
    for m in ("e4 e5 Nc3 Nf6 Qg4 Nxg4"):gmatch("%S+") do play(g, m); g.side = g.pos.side end
    g.side = 0
    local l = game.look(g)
    for _ = 1, 1000 do if l:step(true) then break end end
    test.eq(l.list[1].played, "Qg4")
    test.ok(lessons.byid.vienna.known[chess.new(l.list[1].fen).hash][chess.new(l.list[1].fen):parse(l.list[1].best)], l.list[1].best)
end)

test.case("every level plays a whole game against itself or to move 40", function()
    for level = 1, engine.native and 4 or 2 do
        local g = game.new { side = "w", level = level }
        local save = engine.LEVELS[level]
        engine.LEVELS[level] = { depth = math.min(save.depth, 3), noise = save.noise, nodes = 5000 }
        while not g.done and #g.sans < 80 do g:reply(true); g.side = g.pos.side ~ 8 end
        engine.LEVELS[level] = save
        test.ok(#g.sans > 10, table.concat(g.sans, " "))
        local p = chess.new()
        for _, m in ipairs(g.sans) do assert(p:play(m)) end
        test.eq(p.hash, g.pos.hash)
    end
end)
