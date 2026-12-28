local test = require "test"
local chess = require "chess"
local lua = require "engine_lua"
local has, core = pcall(require, "chesscore")

local FENS = {
    chess.START,
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "8/8/8/4k3/8/8/8/3QK3 b - - 0 1", "4k3/8/8/8/8/8/8/4K2R w K - 0 1",
    "rnbqkb1r/ppp1pppp/5n2/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3",
}
-- Positions with one best move: { FEN, move, depth for the C engine, for Lua's }
local BEST = {
    { "mate in 1", "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "d1d8", 3, 1 },
    { "mate in 2", "7k/8/8/8/8/8/R7/1R4K1 w - - 0 1", "", 6, 3 },
    { "takes the queen", "4k3/8/8/3q4/4P3/8/8/4K3 w - - 0 1", "e4d5", 3, 2 },
    { "a fork", "r3k3/8/8/3N4/8/8/8/4K3 w - - 0 1", "d5c7", 5, 3 },
    { "promotes", "8/P6k/8/8/8/8/8/K7 w - - 0 1", "a7a8q", 5, 2 },
}
for _, e in ipairs { { "Lua", lua, 5 }, { "C", has and core, 4 } } do
    if e[2] then
        for _, b in ipairs(BEST) do
            test.case(e[1] .. " engine: " .. b[1], function()
                local r = e[2].search(b[2], { depth = b[e[3]] }):wait()
                if b[1] == "promotes" then test.ok(r.score > 700)
                elseif b[3] ~= "" then test.eq(chess.uci(r.move), b[3]) else test.eq(r.score, 29997) end
                test.eq(r.pv[1], r.move)
            end)
        end
        test.case(e[1] .. " engine: no move when mated, a time limit, stopping", function()
            local r = e[2].search("k7/1Q6/1K6/8/8/8/8/8 b - - 0 1"):wait()
            test.eq(r.move, nil)
            r = e[2].search(FENS[2], { ms = 200 }):wait()
            test.ok(r.move and r.depth >= 1)
            local s = e[2].search(FENS[2], { ms = 60000 })
            s:poll(); s:stop()
            test.ok(s:wait().move)
            s:close()
        end)
        test.case(e[1] .. " engine: does not repeat a won game into a draw", function()
            local p = chess.new("7k/8/8/8/8/8/R7/1R4K1 w - - 10 40")
            local win = e[2].search(p:fen(), { depth = 1 }):wait()
            p:make(win.move)
            local r = e[2].search("7k/8/8/8/8/8/R7/1R4K1 w - - 10 40", { depth = 1, past = { p.hash } }):wait()
            test.ok(r.move ~= win.move or r.score == 0)
        end)
    end
end

if has then
    test.case("C and Lua agree on moves, hashes and evaluation", function()
        math.randomseed(20261228)
        local n = 0
        for _, f in ipairs(FENS) do
            for _ = 1, 30 do
                local p = chess.new(f)
                for _ = 1, 60 do
                    local list, fen = p:moves(), p:fen()
                    local c = core.moves(fen)
                    table.sort(list); table.sort(c)
                    test.eq(c, list, fen)
                    local v, h = core.eval(fen)
                    test.eq(v, lua.eval(p), fen)
                    test.eq(h, p.hash, fen)
                    n = n + 1
                    if #list == 0 then break end
                    p:make(list[math.random(#list)])
                end
            end
        end
        test.ok(n > 8000, n .. " positions")
    end)
    test.case("C perft, deep", function()
        test.eq(core.perft(FENS[1], 5), 4865609)
        test.eq(core.perft(FENS[2], 4), 4085603)
        test.eq(core.perft(FENS[3], 5), 674624)
        test.eq(core.perft(FENS[4], 4), 422333)
    end)
    test.case("C: wrong arguments are errors", function()
        test.raises(function() core.search("nonsense") end, "bad FEN")
        test.raises(function() core.search(FENS[1], { depth = {} }) end)
        test.raises(function() core.perft(FENS[1], 99) end)
        for _ = 1, 50 do core.search(FENS[2], { ms = 60000 }) end   -- left to the collector
        collectgarbage()
    end)
end
