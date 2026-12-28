local test = require "test"
local chess = require "chess"
local endgame = require "endgame"
local path = package.loaded.app and require("app").asset("assets/endings.bin") or "assets/endings.bin"
if not io.open(path) then path = "/apps/chess-teacher/assets/endings.bin" end

local function probe(fen) return endgame.probe(assert(chess.new(fen))) end

test.case("the tables are there", function() assert(endgame.load(path)) end)

test.case("known positions", function()
    test.eq(probe "7k/8/5K2/8/8/8/8/6Q1 w - - 0 1", 1, "mate in 1")
    test.eq(probe "k7/1Q6/1K6/8/8/8/8/8 b - - 0 1", "mated")
    test.eq(probe "k7/2Q5/1K6/8/8/8/8/8 b - - 0 1", 0, "stalemate")
    test.eq(probe "8/8/8/8/3k4/8/8/K6R b - - 0 1" < 0, true)
    test.eq(probe "4k3/8/4K3/4P3/8/8/8/8 b - - 0 1" < 0, true, "king on the sixth before its pawn")
    test.eq(probe "4k3/8/8/4K3/4P3/8/8/8 w - - 0 1" > 0, true, "Ke6 takes the opposition")
    test.eq(probe "4k3/8/8/4K3/4P3/8/8/8 b - - 0 1", 0)
    test.eq(probe "8/4k3/8/4K3/4P3/8/8/8 w - - 0 1", 0, "Black has the opposition")
    test.eq(probe "8/4k3/8/4K3/4P3/8/8/8 b - - 0 1" < 0, true, "White has it")
    test.eq(probe "k7/8/K7/P7/8/8/8/8 w - - 0 1", 0, "a rook's pawn")
    test.eq(probe "4k3/8/8/8/8/8/8/4KB2 w - - 0 1", nil, "another ending")
end)

test.case("the longest wins are as long as they are known to be", function()
    local longest = {}
    for t, l in ipairs { "Q", "R" } do
        longest[l] = 0
        for wk = 0, 63 do for bk = 0, 63 do for s = 0, 63 do
            if wk % 9 == 0 and wk ~= bk and s ~= wk and s ~= bk then
                local b = {}
                for i = 0, 63 do b[i] = i == wk and "K" or i == bk and "k" or i == s and l or "1" end
                local rows = {}
                for r = 7, 0, -1 do rows[#rows + 1] = table.concat(b, "", r * 8, r * 8 + 7) end
                local p = chess.new(table.concat(rows, "/") .. " w - - 0 1")
                local v = p and endgame.probe(p)
                if v and v > longest[l] then longest[l] = v end
            end
        end end end
    end
    test.eq(longest, { Q = 19, R = 31 }, "mate in 10 and in 16, for these white kings")
end)

test.case("the same from the other side, and turned", function()
    test.eq(probe "8/8/8/4k3/8/8/8/3QK3 w - - 0 1", probe "3qk3/8/8/8/4K3/8/8/8 b - - 0 1")
    test.eq(probe "8/8/8/4k3/8/8/8/3RK3 w - - 0 1", probe "8/8/8/3k4/8/8/8/3KR3 w - - 0 1")
    test.eq(probe "8/2k5/8/8/8/1P6/1K6/8 w - - 0 1", probe "8/5k2/8/8/8/6P1/6K1/8 w - - 0 1")
    test.eq(probe "8/2k5/8/8/8/1P6/1K6/8 w - - 0 1", probe "8/1k6/1p6/8/8/8/2K5/8 b - - 0 1")
end)

test.case("best play against best play ends in mate, on time", function()
    for _, f in ipairs { "8/8/8/4k3/8/8/8/3QK3 w - - 0 1", "8/8/8/4k3/8/8/8/3RK3 w - - 0 1", "8/8/8/3k4/8/3K4/3P4/8 b - - 0 1",
        "8/3p4/3k4/8/3K4/8/8/8 w - - 0 1" } do
        local p = assert(chess.new(f))
        local v = endgame.probe(p)
        test.ok(v ~= 0, f)
        while v ~= 0 and v ~= "mated" do
            local best = endgame.moves(p)[1]
            test.eq(best.value, v, p:fen())
            p:make(best.move)
            local w = endgame.probe(p)
            test.ok(w == "mated" and v == 1 or w == (v > 0 and 1 - v or -v - 1), p:fen())
            v = w
        end
        test.eq(p:over(), "mate")
    end
end)
