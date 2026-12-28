-- What the openings teach, looked at by the C engine: no blunders, and traps
-- that win. 60,000 positions a search, several at once.
local test = require "test"
local chess = require "chess"
local lessons = require "lessons"
local engine = require "engine"
lessons.load()

local function look(p) return engine.search(p:fen(), { nodes = 60000 }) end

test.case("the C engine is there", function() test.ok(engine.native) end)
for _, lesson in ipairs(lessons.list) do
    if lesson.kind == "opening" then
        test.case(lesson.id .. ": no blunder is taught", function()
            lessons.prepare(lesson)
            for _, line in ipairs(lesson.lines) do
                local p, jobs = chess.new(line.fen), {}
                for i, mv in ipairs(line.moves) do
                    local before = mv.mine and look(p)
                    p:make(mv.m)
                    if mv.mine then jobs[#jobs + 1] = { i, mv[1], before, not p:over() and look(p) } end
                    if #jobs >= 4 or i == #line.moves then
                        for _, j in ipairs(jobs) do
                            local best = j[3]:wait().score
                            local got = j[4] and -j[4]:wait().score or 30000
                            -- a gambit may cost a pawn or a little more
                            test.ok(got > best - 170 or got > 250, ("%s move %d %s: %d, best %d"):format(line.key, j[1], j[2], got, best))
                        end
                        jobs = {}
                    end
                end
                local mine
                if p:over() == "mate" then mine = p.side == (line.side == "w" and 8 or 0) and 30000 or -30000
                else
                    mine = look(p):wait().score
                    if (p.side == 0) ~= (line.side == "w") then mine = -mine end
                end
                -- the Fried Liver is an attack for a knight, not won by counting
                local need = line.trap and line.id ~= "liver" and 150 or -170
                test.ok(mine > need, line.key .. ": at the end " .. mine)
            end
        end)
    end
end
