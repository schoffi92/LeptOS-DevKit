local test = require "test"
local chess = require "chess"

-- Move counts everybody agrees on (chessprogramming.org, "Perft Results").
local PERFT = {
    { "start", chess.START, { 20, 400, 8902 } },
    { "kiwipete", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", { 48, 2039 } },
    { "rook ending", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", { 14, 191, 2812 } },
    { "promotions", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", { 6, 264, 9467 } },
    { "position 5", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", { 44, 1486 } },
    { "position 6", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", { 46, 2079 } },
}
for _, t in ipairs(PERFT) do
    test.case("perft " .. t[1], function()
        local p = assert(chess.new(t[2]))
        for d, n in ipairs(t[3]) do test.eq(p:perft(d), n, "depth " .. d) end
        test.eq(p:fen(), t[2], "unmade")
    end)
end

test.case("the hash does not depend on the way there", function()
    local a, b = chess.new(), chess.new()
    for m in ("Nf3 d5 d4 Nf6"):gmatch("%S+") do assert(a:play(m)) end
    for m in ("d4 Nf6 Nf3 d5"):gmatch("%S+") do assert(b:play(m)) end
    test.eq(a.hash, b.hash)
    test.eq(chess.new(a:fen()).hash, a.hash, "from its FEN")
    while a.n > 0 do a:unmake() end
    test.eq(a.hash, chess.new().hash, "all taken back")
end)

test.case("SAN", function()
    local p = chess.new("1k6/8/8/3p4/R6R/8/4P3/2N1K1N1 w - - 0 1")
    test.eq(p:san(p:parse("a4d4")), "Rad4")
    test.eq(p:san(p:parse("a4a8")), "Ra8+")
    test.eq(p:parse("Ne2"), nil, "a pawn is there")
end)

test.case("SAN: rank, capture, promotion, mate, castling, en passant", function()
    local p = chess.new("1k6/4P3/8/R7/8/8/8/R3K2R w KQ - 0 1")
    test.eq(p:san(p:parse("a1a3")), "R1a3")
    test.eq(p:san(p:parse("e7e8q")), "e8=Q+")
    test.eq(p:san(p:parse("0-0")), "O-O")
    test.eq(p:san(p:parse("O-O-O")), "O-O-O")
    p = chess.new("6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1")
    test.eq(p:san(p:parse("Ra8")), "Ra8#")
    p = chess.new()
    for m in ("e4 a6 e5 d5"):gmatch("%S+") do assert(p:play(m)) end
    test.eq(p:san(p:parse("exd6")), "exd6")
    p:play("exd6")
    test.eq(p.b[chess.sq "d5"], 0)
end)

test.case("the end of a game", function()
    local function over(fen) return assert(chess.new(fen)):over() end
    test.eq(over("k7/1Q6/1K6/8/8/8/8/8 b - - 0 1"), "mate")
    test.eq(over("k7/2Q5/1K6/8/8/8/8/8 b - - 0 1"), "stalemate")
    test.eq(over("k7/8/1K6/8/8/8/8/6N1 w - - 0 1"), "material")
    test.eq(over("k7/8/1K6/8/8/8/8/6R1 w - - 100 90"), "fifty")
    test.eq(over("kb6/8/1K6/8/8/8/8/6N1 w - - 0 1"), nil)
    local p = chess.new()
    for _ = 1, 2 do for m in ("Nf3 Nf6 Ng1 Ng8"):gmatch("%S+") do assert(p:play(m)) end end
    test.eq(p:over(), "repetition")
end)

test.case("FENs that are none", function()
    for _, f in ipairs { "", "8/8/8/8/8/8/8/8 w - - 0 1", "k7/8/8/8/8/8/8/K6 w - - 0 1", "kk6/8/8/8/8/8/8/K7 w - - 0 1",
        "k6R/8/8/8/8/8/8/K7 w - - 0 1" } do
        test.eq(chess.new(f), nil, f)
    end
end)
