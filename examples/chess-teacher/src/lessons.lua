-- lessons.lua: the lessons in src/lessons/, and what is worked out from them.
--
-- A lesson: { id, kind = "opening" or "ending", title, intro, ideas = {...},
--   lines = { line, ... } }
-- A line: { id, name, side = "w" or "b" (the learner's), fen = (the usual
--   start if missing), trap = true, and either moves = { move, ... } or
--   goal = "mate", "promote" or "draw": played out against the computer }
-- A move: { "SAN", "comment", arrows = "e2e4 ...", marks = "e4 ...",
--   alt = { [SAN of another move] = "why not" } }

local chess = require "chess"
local M = { list = {}, byid = {} }

local FILES = { "kings_gambit", "queens_gambit", "vienna", "italian", "dragon",
    "two_rooks", "queen_mate", "rook_mate", "king_pawn", "rook_endings" }

-- `translate` is app.tr, or nothing.
function M.load(translate)
    local tr = translate or function(s) return s end
    M.list, M.byid = {}, {}
    M.own_name = tr("From your games")
    for i, f in ipairs(FILES) do
        local l = require("lessons." .. f)(tr)
        M.list[i], M.byid[l.id] = l, l
        for _, line in ipairs(l.lines) do line.lesson = l; line.key = l.id .. "/" .. line.id end
    end
    return M.list
end

function M.line(key)
    local l = M.byid[key:match("^[^/]+") or ""]
    for _, line in ipairs(l and l.lines or {}) do if line.key == key then return line end end
end

-- Work out a lesson's moves, once: each move gets m (its integer) and, if it
-- is the learner's, card: its name for reviews. The same move in the same
-- position is one card, however many lines go through it.
-- lesson.known[hash][m] is the first line where the learner plays m there.
function M.prepare(lesson)
    if lesson.known then return lesson end
    local known, cards = {}, {}
    for _, line in ipairs(lesson.lines) do
        if line.moves then
            local p = assert(chess.new(line.fen))
            for i, mv in ipairs(line.moves) do
                local mine = (p.side == 0) == (line.side == "w")
                local m = assert(p:parse(mv[1]), line.key .. ": move " .. i .. ", " .. mv[1] .. ", is not legal")
                mv.m, mv.mine = m, mine
                if mine then
                    local k = known[p.hash] or {}
                    known[p.hash] = k
                    k[m] = k[m] or { line = line, ply = i }
                    mv.card = k[m].line.key .. "/" .. k[m].ply
                    cards[mv.card] = cards[mv.card] or { line = line, ply = i }
                end
                p:make(m)
            end
        end
    end
    lesson.known, lesson.cards = known, cards
    return lesson
end

-- A card for a position of the learner's own games: all of it is in the name.
function M.own_card(fen, san) return "own|" .. fen .. "|" .. san end

local function own(id)
    local fen, san = id:match("^own|([^|]+)|([^|]+)$")
    local p = fen and chess.new(fen)
    local m = p and p:parse(san)
    if not m then return nil end
    return { key = "own", id = "own", name = M.own_name, side = p.side == 0 and "w" or "b", fen = fen,
        moves = { { san, m = m, mine = true, card = id } }, lesson = { id = "own", title = M.own_name, known = {} } }, 1
end

-- The lessons' own move in a position, if they have one for the side to move.
function M.move_for(pos)
    for _, l in ipairs(M.list) do
        if l.kind == "opening" then
            for m, k in pairs(M.prepare(l).known[pos.hash] or {}) do if not k.line.trap then return m end end
        end
    end
end

-- The line and the ply of a card, or nil if the lessons have changed.
function M.card(id)
    if id:sub(1, 4) == "own|" then return own(id) end
    local l = M.byid[id:match("^[^/]+") or ""]
    local c = l and M.prepare(l).cards[id]
    if c then return c.line, c.ply end
end

-- The position before the line's move `ply`.
function M.position(line, ply)
    M.prepare(line.lesson)
    local p = assert(chess.new(line.fen))
    for i = 1, ply - 1 do p:make(line.moves[i].m) end
    return p
end

return M
