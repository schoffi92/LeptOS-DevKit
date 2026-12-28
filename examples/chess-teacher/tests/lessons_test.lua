-- Every move and every claim of the lessons that a program can check.
local test = require "test"
local chess = require "chess"
local lessons = require "lessons"
local endgame = require "endgame"
local ok, app = pcall(require, "app")
endgame.load(ok and app.asset("assets/endings.bin") or "assets/endings.bin")
if not endgame.loaded() then endgame.load("/apps/chess-teacher/assets/endings.bin") end
lessons.load()

test.case("five openings, five endings", function()
    local n = { opening = 0, ending = 0 }
    for _, l in ipairs(lessons.list) do n[l.kind] = n[l.kind] + 1 end
    test.eq(n, { opening = 5, ending = 5 })
    test.ok(endgame.loaded())
end)

for _, lesson in ipairs(lessons.list) do
    test.case(lesson.id .. ": moves, notation, marks", function()
        lessons.prepare(lesson)
        local ids = {}
        for _, line in ipairs(lesson.lines) do
            local at = line.key
            test.ok(not ids[line.id], at .. " twice"); ids[line.id] = true
            test.ok(line.side == "w" or line.side == "b", at)
            local p = assert(chess.new(line.fen), at)
            if line.goal then
                test.ok(not line.moves and (p.side == 0) == (line.side == "w"), at)
            end
            local mine, text = 0, 0
            for i, mv in ipairs(line.moves or {}) do
                local w = ("%s, move %d %s"):format(at, i, mv[1])
                test.eq(p:san(mv.m), mv[1], w)          -- checks and mates are claimed rightly
                for a in (mv.alt and next(mv.alt) and "x" or ""):gmatch(".") do
                    for san, why in pairs(mv.alt) do
                        local m = p:parse(san)
                        test.ok(m and m ~= mv.m and #why > 0, w .. ": alt " .. san)
                        if why:find("^Stalemate") then
                            p:make(m); test.eq(p:over(), "stalemate", w); p:unmake()
                        end
                    end
                end
                if mv.alt then test.ok(mv.mine, w .. ": alt for the other side") end
                p:make(mv.m)
                for a in (mv.arrows or ""):gmatch("%S+") do
                    test.ok(#a == 4 and chess.sq(a:sub(1, 2)) and chess.sq(a:sub(3)), w .. ": arrow " .. a)
                end
                for m in (mv.marks or ""):gmatch("%S+") do test.ok(chess.sq(m), w .. ": mark " .. m) end
                if mv.mine then mine = mine + 1 end
                if mv[2] then text = text + 1 end
            end
            if line.moves then test.ok(mine > 0 and text > 0, at) end
        end
    end)
end

test.case("no move of the learner's gives a won ending or a draw away", function()
    local n = 0
    for _, lesson in ipairs(lessons.list) do
        for _, line in ipairs(lesson.lines) do
            local p = chess.new(line.fen)
            for i, mv in ipairs(line.moves or {}) do
                local v = endgame.probe(p)
                p:make(mv.m)
                local w = endgame.probe(p)
                if mv.mine and type(v) == "number" and p:over() ~= "mate" then
                    n = n + 1
                    local kept = v > 0 and type(w) == "number" and w < 0 or v == 0 and w == 0
                    test.ok(kept, ("%s move %d %s: %s to %s"):format(line.key, i, mv[1], v, tostring(w)))
                end
            end
            if line.goal and type(endgame.probe(chess.new(line.fen))) == "number" then
                local v = endgame.probe(chess.new(line.fen))
                test.ok(line.goal == "draw" and v == 0 or line.goal ~= "draw" and v > 0, line.key .. ": the goal can be reached")
            end
        end
    end
    test.ok(n > 25, n .. " moves")
end)
