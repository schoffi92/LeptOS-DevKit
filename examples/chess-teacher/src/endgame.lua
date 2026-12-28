-- endgame.lua: perfect play with king and queen, rook or pawn against a
-- king, from assets/endings.bin (tools/mktables.c has its layout).

local chess = require "chess"
local M = {}
local data

function M.load(path)
    local f, e = io.open(path, "rb")
    if not f then return nil, e end
    data = f:read("a")
    f:close()
    if #data ~= 4 * 10 * 4096 + 2 * 24 * 4096 then data = nil; return nil, "endings.bin: the wrong size" end
    return true
end
function M.loaded() return data ~= nil end

-- Which of the ten squares, by rank * 8 + file with rank <= file <= 3
local TEN = {}
do local n = 0; for r = 0, 3 do for c = r, 3 do TEN[r * 8 + c] = n; n = n + 1 end end end

-- For the side to move: half moves to mate (> 0: it mates; < 0 or "mated":
-- it is mated), 0: a draw. nil: not one of these endings.
function M.probe(p)
    if not data then return nil end
    local piece, kind
    local b = p.b
    for r = 0, 0x70, 16 do
        for s = r, r + 7 do
            local x = b[s]
            if x ~= 0 and x & 7 ~= 6 then
                if piece then return nil end
                piece, kind = s, x
            end
        end
    end
    if not piece then return 0 end
    local k, strong = kind & 7, kind & 8
    if k ~= 1 and k ~= 4 and k ~= 5 then return nil end
    local flip = strong == 8 and 0x70 or 0          -- Black's piece: from the other side
    local wk, bk, s = p.king[strong] ~ flip, p.king[strong ~ 8] ~ flip, piece ~ flip
    local side = p.side == strong and 0 or 1
    local at
    if k == 1 then
        if s & 7 > 3 then wk, bk, s = wk ~ 7, bk ~ 7, s ~ 7 end
        local pawn = (s & 7) * 6 + (s >> 4) - 1
        at = 4 * 10 * 4096 + ((side * 24 + pawn) * 64 + (wk >> 4) * 8 + (wk & 7)) * 64 + (bk >> 4) * 8 + (bk & 7)
    else
        if wk & 7 > 3 then wk, bk, s = wk ~ 7, bk ~ 7, s ~ 7 end
        if wk >> 4 > 3 then wk, bk, s = wk ~ 0x70, bk ~ 0x70, s ~ 0x70 end
        if wk >> 4 > wk & 7 then
            local function turn(q) return (q & 7) << 4 | q >> 4 end
            wk, bk, s = turn(wk), turn(bk), turn(s)
        end
        at = ((((k == 5 and 0 or 2) + side) * 10 + TEN[(wk >> 4) * 8 + (wk & 7)]) * 64 + (bk >> 4) * 8 + (bk & 7)) * 64
            + (s >> 4) * 8 + (s & 7)
    end
    local v = data:byte(at + 1)
    if v == 255 then return nil end
    if v == 0 then return 0 end
    if side == 0 then return v - 1 end
    return v == 1 and "mated" or 1 - v
end

-- Every legal move with its value for the mover, the best first: a number
-- of half moves as from probe() after the move, turned round.
function M.moves(p)
    if not M.probe(p) then return nil end
    local out = {}
    for _, m in ipairs(p:moves()) do
        p:make(m)
        local v = M.probe(p)
        p:unmake()
        if v == nil then v = 0 end                      -- a new knight or bishop cannot mate alone
        if v == "mated" then v = 1 elseif v > 0 then v = -v - 1 elseif v < 0 then v = 1 - v end
        out[#out + 1] = { move = m, value = v }
    end
    local function rank(v) return v > 0 and 1000 - v or v < 0 and -1000 - v or 0 end
    table.sort(out, function(a, c)
        local x, y = rank(a.value), rank(c.value)
        if x ~= y then return x > y end
        return a.move < c.move
    end)
    return out
end

return M
