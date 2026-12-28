-- chess.lua: the rules of chess, FEN and SAN, in Lua.
--
-- Squares are 0x88: rank * 16 + file, a1 = 0, h8 = 0x77. Pieces are
-- 1..6 (pawn, knight, bishop, rook, queen, king), + 8 for Black; 0: empty.
-- A move is an integer: from | to << 7 | promotion << 14 | flag << 17.
-- csrc/rules.h has the same in C.

local M = { _VERSION = "1.0" }

local P, N, B, R, Q, K = 1, 2, 3, 4, 5, 6
local EP, CASTLE, DOUBLE = 1, 2, 4
M.PAWN, M.KNIGHT, M.BISHOP, M.ROOK, M.QUEEN, M.KING = P, N, B, R, Q, K
M.START = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

local LETTER = "PNBRQK"
local KNIGHT = { 14, 18, 31, 33, -14, -18, -31, -33 }
local KINGD = { 1, -1, 16, -16, 15, -15, 17, -17 }
local DIAG, LINE = { 15, -15, 17, -17 }, { 1, -1, 16, -16 }
local DIRS = { [N] = KNIGHT, [B] = DIAG, [R] = LINE, [Q] = KINGD, [K] = KINGD }

-- What castling rights are left after a move from or to a square.
local KEEP = {}
for s = 0, 127 do KEEP[s] = 15 end
KEEP[0x00], KEEP[0x07], KEEP[0x04] = 13, 14, 12
KEEP[0x70], KEEP[0x77], KEEP[0x74] = 7, 11, 3

-- ---- Hash keys (the same position: the same number) ----------------------
local Z, ZSIDE, ZCASTLE, ZEP = {}, 0, {}, {}
do
    local x = 0x2545F4914F6CDD1D
    local function rnd()
        x = x ~ (x << 13); x = x ~ (x >> 7); x = x ~ (x << 17)
        return x
    end
    for p = 1, 14 do Z[p] = {}; for s = 0, 127 do Z[p][s] = rnd() end end
    ZSIDE = rnd()
    for i = 0, 15 do ZCASTLE[i] = rnd() end
    for f = 0, 7 do ZEP[f] = rnd() end
end

-- ---- Squares and moves ----------------------------------------------------
function M.sq(name)
    local f, r = name:byte(1, 2)
    if #name ~= 2 or f < 97 or f > 104 or r < 49 or r > 56 then return nil end
    return (r - 49) * 16 + f - 97
end
function M.name(s) return string.char(97 + (s & 7), 49 + (s >> 4)) end
function M.from(m) return m & 127 end
function M.to(m) return (m >> 7) & 127 end
function M.promo(m) return (m >> 14) & 7 end
function M.uci(m)
    local p = (m >> 14) & 7
    return M.name(m & 127) .. M.name((m >> 7) & 127) .. (p > 0 and ("nbrq"):sub(p - 1, p - 1) or "")
end

-- ---- A position -------------------------------------------------------------
local Pos = {}
Pos.__index = Pos

function M.new(fen)
    fen = fen or M.START
    local board, side, castle, ep, half, full = fen:match("^(%S+)%s+([wb])%s+(%S+)%s+(%S+)%s*(%d*)%s*(%d*)")
    if not board then return nil, "not a FEN" end
    local p = setmetatable({ b = {}, side = side == "w" and 0 or 8, castle = 0, ep = -1,
        half = tonumber(half) or 0, full = tonumber(full) or 1, hash = 0, king = {}, stack = {}, n = 0 }, Pos)
    for s = 0, 127 do p.b[s] = 0 end
    local r, f = 7, 0
    for c in board:gmatch(".") do
        if c == "/" then
            if f ~= 8 then return nil, "bad FEN: a rank is not 8 squares" end
            r, f = r - 1, 0
        elseif c:match("[1-8]") then f = f + tonumber(c)
        else
            local k = LETTER:find(c:upper(), 1, true)
            if not k or f > 7 or r < 0 then return nil, "bad FEN: " .. c end
            if c:match("%l") then k = k + 8 end
            local s = r * 16 + f
            p.b[s] = k
            p.hash = p.hash ~ Z[k][s]
            if k & 7 == K then
                if p.king[k & 8] then return nil, "bad FEN: two kings of a colour" end
                p.king[k & 8] = s
            end
            f = f + 1
        end
    end
    if r ~= 0 or f ~= 8 or not p.king[0] or not p.king[8] then return nil, "bad FEN: ranks or kings missing" end
    for c, bit in ("K1Q2k4q8"):gmatch("(%a)(%d)") do
        if castle:find(c, 1, true) then p.castle = p.castle | tonumber(bit) end
    end
    -- Rights without the king and rook at home are dropped.
    local b = p.b
    if b[4] ~= K then p.castle = p.castle & 12 end
    if b[0x74] ~= K + 8 then p.castle = p.castle & 3 end
    if b[7] ~= R then p.castle = p.castle & 14 end
    if b[0] ~= R then p.castle = p.castle & 13 end
    if b[0x77] ~= R + 8 then p.castle = p.castle & 11 end
    if b[0x70] ~= R + 8 then p.castle = p.castle & 7 end
    if ep ~= "-" then p.ep = M.sq(ep) or -1 end
    p.hash = p.hash ~ ZCASTLE[p.castle]
    if p.side == 8 then p.hash = p.hash ~ ZSIDE end
    if p.ep >= 0 then p.hash = p.hash ~ ZEP[p.ep & 7] end
    if p:attacked(p.king[p.side ~ 8], p.side) then return nil, "bad FEN: the side not to move is in check" end
    return p
end

function Pos:fen()
    local t = {}
    for r = 7, 0, -1 do
        local e = 0
        for f = 0, 7 do
            local x = self.b[r * 16 + f]
            if x == 0 then e = e + 1
            else
                if e > 0 then t[#t + 1] = e; e = 0 end
                local c = LETTER:sub(x & 7, x & 7)
                t[#t + 1] = x > 8 and c:lower() or c
            end
        end
        if e > 0 then t[#t + 1] = e end
        if r > 0 then t[#t + 1] = "/" end
    end
    local c = ""
    for i, l in ipairs { "K", "Q", "k", "q" } do if self.castle & (1 << (i - 1)) ~= 0 then c = c .. l end end
    return ("%s %s %s %s %d %d"):format(table.concat(t), self.side == 0 and "w" or "b", c == "" and "-" or c,
        self.ep >= 0 and M.name(self.ep) or "-", self.half, self.full)
end

function Pos:copy() return M.new(self:fen()) end

-- Is square s attacked by `by` (0 or 8)?
function Pos:attacked(s, by)
    local b = self.b
    local d = by == 0 and -16 or 16
    local a = s + d - 1
    if a & 0x88 == 0 and b[a] == P + by then return true end
    a = s + d + 1
    if a & 0x88 == 0 and b[a] == P + by then return true end
    for i = 1, 8 do
        a = s + KNIGHT[i]
        if a & 0x88 == 0 and b[a] == N + by then return true end
    end
    for i = 1, 8 do
        local step = KINGD[i]
        a = s + step
        if a & 0x88 == 0 and b[a] == K + by then return true end
        while a & 0x88 == 0 do
            local x = b[a]
            if x ~= 0 then
                if x == Q + by or x == (i <= 4 and R or B) + by then return true end
                break
            end
            a = a + step
        end
    end
    return false
end

function Pos:in_check() return self:attacked(self.king[self.side], self.side ~ 8) end

-- Moves that may leave the own king in check; captures only if asked.
function Pos:pseudo(caps)
    local b, me, out, n = self.b, self.side, {}, 0
    local up, home, last = me == 0 and 16 or -16, me == 0 and 1 or 6, me == 0 and 7 or 0
    for r = 0, 0x70, 16 do
        for s = r, r + 7 do
            local x = b[s]
            if x ~= 0 and x & 8 == me then
                local k = x & 7
                if k == P then
                    local function add(t, flag)
                        if t >> 4 == last then
                            for pr = Q, N, -1 do n = n + 1; out[n] = s | t << 7 | pr << 14 end
                        else n = n + 1; out[n] = s | t << 7 | flag << 17 end
                    end
                    local t = s + up
                    if b[t] == 0 then
                        if not caps or t >> 4 == last then add(t, 0) end
                        if not caps and s >> 4 == home and b[t + up] == 0 then add(t + up, DOUBLE) end
                    end
                    for d = -1, 1, 2 do
                        t = s + up + d
                        if t & 0x88 == 0 then
                            if b[t] ~= 0 and b[t] & 8 ~= me then add(t, 0)
                            elseif t == self.ep and b[t] == 0 and b[t - up] == P + (me ~ 8) then add(t, EP) end
                        end
                    end
                else
                    local slide, dirs = k >= B and k <= Q, DIRS[k]
                    for i = 1, #dirs do
                        local d = dirs[i]
                        local t = s + d
                        while t & 0x88 == 0 do
                            local y = b[t]
                            if y == 0 then
                                if not caps then n = n + 1; out[n] = s | t << 7 end
                            else
                                if y & 8 ~= me then n = n + 1; out[n] = s | t << 7 end
                                break
                            end
                            if not slide then break end
                            t = t + d
                        end
                    end
                end
            end
        end
    end
    if not caps then
        local rights, s, op = self.castle >> (me == 0 and 0 or 2), me == 0 and 4 or 0x74, me ~ 8
        if rights & 3 ~= 0 and not self:attacked(s, op) then
            if rights & 1 ~= 0 and b[s + 1] == 0 and b[s + 2] == 0 and not self:attacked(s + 1, op) then
                n = n + 1; out[n] = s | (s + 2) << 7 | CASTLE << 17
            end
            if rights & 2 ~= 0 and b[s - 1] == 0 and b[s - 2] == 0 and b[s - 3] == 0 and not self:attacked(s - 1, op) then
                n = n + 1; out[n] = s | (s - 2) << 7 | CASTLE << 17
            end
        end
    end
    return out, n
end

-- Play m. False, and nothing played, if it leaves the own king in check.
function Pos:make(m)
    local b, me, h = self.b, self.side, self.hash
    local from, to, promo, flag = m & 127, (m >> 7) & 127, (m >> 14) & 7, m >> 17
    local x, cap, capsq = b[from], b[to], to
    if flag == EP then capsq = to + (me == 0 and -16 or 16); cap = b[capsq] end
    self.n = self.n + 1
    self.stack[self.n] = { m, cap, self.castle, self.ep, self.half, h }
    if cap ~= 0 then b[capsq] = 0; h = h ~ Z[cap][capsq] end
    b[from] = 0
    local y = promo > 0 and promo + me or x
    b[to] = y
    h = h ~ Z[x][from] ~ Z[y][to]
    if x & 7 == K then self.king[me] = to end
    if flag == CASTLE then
        local rf, rt = to + 1, to - 1
        if to < from then rf, rt = to - 2, to + 1 end
        b[rt], b[rf] = b[rf], 0
        h = h ~ Z[R + me][rf] ~ Z[R + me][rt]
    end
    if self.ep >= 0 then h = h ~ ZEP[self.ep & 7] end
    self.ep = -1
    if flag == DOUBLE then
        -- Only if a pawn stands ready to take, so that repetitions are seen.
        local op = P + (me ~ 8)
        if (to + 1) & 0x88 == 0 and b[to + 1] == op or (to - 1) & 0x88 == 0 and b[to - 1] == op then
            self.ep = (from + to) // 2
            h = h ~ ZEP[self.ep & 7]
        end
    end
    local c = self.castle & KEEP[from] & KEEP[to]
    if c ~= self.castle then h = h ~ ZCASTLE[self.castle] ~ ZCASTLE[c]; self.castle = c end
    self.half = (x & 7 == P or cap ~= 0) and 0 or self.half + 1
    if me == 8 then self.full = self.full + 1 end
    self.side = me ~ 8
    self.hash = h ~ ZSIDE
    if self:attacked(self.king[me], me ~ 8) then self:unmake(); return false end
    return true
end

function Pos:unmake()
    local u = self.stack[self.n]
    self.stack[self.n] = nil
    self.n = self.n - 1
    local b, m = self.b, u[1]
    local from, to, promo, flag = m & 127, (m >> 7) & 127, (m >> 14) & 7, m >> 17
    self.side = self.side ~ 8
    local me = self.side
    local x = promo > 0 and P + me or b[to]
    b[from], b[to] = x, 0
    if flag == EP then b[to + (me == 0 and -16 or 16)] = u[2] else b[to] = u[2] end
    if x & 7 == K then self.king[me] = from end
    if flag == CASTLE then
        local rf, rt = to + 1, to - 1
        if to < from then rf, rt = to - 2, to + 1 end
        b[rf], b[rt] = b[rt], 0
    end
    self.castle, self.ep, self.half, self.hash = u[3], u[4], u[5], u[6]
    if me == 8 then self.full = self.full - 1 end
    return m
end

-- Passing the move, for the engine.
function Pos:null()
    self.n = self.n + 1
    self.stack[self.n] = { 0, 0, self.castle, self.ep, self.half, self.hash }
    if self.ep >= 0 then self.hash = self.hash ~ ZEP[self.ep & 7]; self.ep = -1 end
    self.side = self.side ~ 8
    self.hash = self.hash ~ ZSIDE
end
function Pos:unnull()
    local u = self.stack[self.n]
    self.stack[self.n] = nil
    self.n = self.n - 1
    self.side, self.ep, self.hash = self.side ~ 8, u[4], u[6]
end

function Pos:moves()
    local out = {}
    for _, m in ipairs((self:pseudo())) do
        if self:make(m) then self:unmake(); out[#out + 1] = m end
    end
    return out
end

function Pos:perft(depth)
    if depth == 0 then return 1 end
    local total = 0
    for _, m in ipairs((self:pseudo())) do
        if self:make(m) then total = total + self:perft(depth - 1); self:unmake() end
    end
    return total
end

-- How often this position has been on the board, now included.
function Pos:repeated()
    local c = 1
    for i = self.n, math.max(1, self.n - self.half + 1), -1 do
        if self.stack[i][6] == self.hash then c = c + 1 end
    end
    return c
end

-- Can nobody mate any more, however badly they play?
function Pos:dead()
    local minor, colours = 0, {}
    for r = 0, 0x70, 16 do
        for s = r, r + 7 do
            local k = self.b[s] & 7
            if k == P or k == R or k == Q then return false end
            if k == N then minor = minor + 1; colours.n = true end
            if k == B then minor = minor + 1; colours[(s + (s >> 4)) & 1] = true end
        end
    end
    return minor <= 1 or not colours.n and not (colours[0] and colours[1])
end

-- nil while the game goes on, else "mate", "stalemate", "material",
-- "repetition" or "fifty".
function Pos:over()
    if #self:moves() == 0 then return self:in_check() and "mate" or "stalemate" end
    if self:dead() then return "material" end
    if self:repeated() >= 3 then return "repetition" end
    if self.half >= 100 then return "fifty" end
end

-- ---- SAN -----------------------------------------------------------------------
function Pos:san(m)
    local from, to, promo = m & 127, (m >> 7) & 127, (m >> 14) & 7
    local k = self.b[from] & 7
    local s
    if m >> 17 == CASTLE then s = to > from and "O-O" or "O-O-O"
    else
        local cap = self.b[to] ~= 0 or m >> 17 == EP
        if k == P then
            s = (cap and M.name(from):sub(1, 1) .. "x" or "") .. M.name(to)
            if promo > 0 then s = s .. "=" .. LETTER:sub(promo, promo) end
        else
            local same, file, rank = false, false, false
            for _, o in ipairs(self:moves()) do
                local f = o & 127
                if (o >> 7) & 127 == to and f ~= from and self.b[f] == self.b[from] then
                    same = true
                    if f & 7 == from & 7 then file = true end
                    if f >> 4 == from >> 4 then rank = true end
                end
            end
            local d = ""
            if same then
                local nm = M.name(from)
                d = not file and nm:sub(1, 1) or not rank and nm:sub(2, 2) or nm
            end
            s = LETTER:sub(k, k) .. d .. (cap and "x" or "") .. M.name(to)
        end
    end
    self:make(m)
    if self:in_check() then s = s .. (#self:moves() == 0 and "#" or "+") end
    self:unmake()
    return s
end

local function plain(s) return (s:gsub("[+#!?]", ""):gsub("0", "O")) end

-- The legal move written as SAN ("Nf3", "exd5", "O-O") or UCI ("g1f3").
function Pos:parse(text)
    local want = plain(text)
    local piece = LETTER:find(want:sub(1, 1), 1, true) or want:sub(1, 1) == "O" and K or P
    local to = want:match("([a-h][1-8])[=NBRQ]*$")
    for _, m in ipairs(self:moves()) do
        if M.uci(m) == text then return m end
        -- san() is slow: only for moves that can be meant
        if self.b[m & 127] & 7 == piece and (not to or M.name((m >> 7) & 127) == to) and plain(self:san(m)) == want then
            return m
        end
    end
end

function Pos:play(text)
    local m = self:parse(text)
    if not m then return nil, ("no legal move %s in %s"):format(text, self:fen()) end
    self:make(m)
    return m
end

return M
