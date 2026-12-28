-- board.lua: the board: pieces, marks and arrows, and moving with the mouse
-- (click or drag) or the keyboard (arrows and Enter).

local gfx = require "gfx"
local app = require "app"
local chess = require "chess"
local ui = require "ui"

local M = { SQ = 64 }
local LIGHT, DARK = 0xF0D9B5, 0xB58863
local SELECT, LAST, MARK, CHECK, DOT = 0x7FA650, 0xE8D06A, 0xD9803A, 0xE05040, 0x5F7F3A
local images = {}
local Board = {}
Board.__index = Board

function M.load()
    for c, side in pairs { w = 0, b = 8 } do
        for i, k in ipairs { "P", "N", "B", "R", "Q", "K" } do
            local f = assert(io.open(app.asset("assets/pieces/" .. c .. k .. ".png"), "rb"))
            images[i + side] = assert(gfx.loadimage(f:read("a")))
            f:close()
        end
    end
end

-- move(m): called when the user has made the legal move m
function M.new(x, y, move)
    return setmetatable({ x = x, y = y, move = move, flip = false, marks = {}, arrows = {}, cursor = 0x34 }, Board)
end

function Board:at(s)
    local f, r = s & 7, s >> 4
    if self.flip then f, r = 7 - f, 7 - r end
    return self.x + f * M.SQ, self.y + (7 - r) * M.SQ
end
function Board:square(x, y)
    local f, r = (x - self.x) // M.SQ, 7 - (y - self.y) // M.SQ
    if f < 0 or f > 7 or r < 0 or r > 7 then return nil end
    if self.flip then f, r = 7 - f, 7 - r end
    return (r * 16 + f) | 0
end

function Board:clear() self.marks, self.arrows, self.chosen, self.promoting, self.drag = {}, {}, nil, nil, nil end

-- marks and arrows as a lesson has them: "e4 d5", "g1f3 f1c4"
function Board:show(marks, arrows)
    self.marks, self.arrows = {}, {}
    for s in (marks or ""):gmatch("%S+") do self.marks[chess.sq(s)] = true end
    for a in (arrows or ""):gmatch("%S+") do self.arrows[#self.arrows + 1] = { chess.sq(a:sub(1, 2)), chess.sq(a:sub(3)) } end
end

-- Let the piece of the move m slide; `pos` has it already.
function Board:slide(m)
    self.last = m
    self.anim = { from = chess.from(m), to = chess.to(m), start = gfx.clock() }
    local function tick() if self.anim then app.after(15, tick) end end
    app.after(15, tick)
end

local function mix(a, b, t)
    local c = 0
    for s = 0, 16, 8 do c = c | (((a >> s & 255) * (1 - t) + (b >> s & 255) * t) // 1 | 0) << s end
    return c
end

local function arrow(w, x1, y1, x2, y2)
    local dx, dy = x2 - x1, y2 - y1
    local len = math.sqrt(dx * dx + dy * dy)
    dx, dy = dx / len, dy / len
    local function dot(at, r) w:ellipse((x1 + dx * at) // 1 | 0, (y1 + dy * at) // 1 | 0, r // 1 | 0, r // 1 | 0, 0x2F6FB0) end
    for i = 14, (len - 24) // 1, 2 do dot(i, 4) end
    -- the head: ever smaller dots across the line
    for i = 0, 22 do
        local half = (22 - i) * 0.55
        for j = -half, half, 2 do
            w:ellipse((x1 + dx * (len - 24 + i) - dy * j) // 1 | 0, (y1 + dy * (len - 24 + i) + dx * j) // 1 | 0, 1, 1, 0x2F6FB0)
        end
    end
end

function Board:draw(w, pos, side)
    local SQ = M.SQ
    self.pos, self.side = pos, side
    if self.anim and gfx.clock() - self.anim.start > 160 then self.anim = nil end
    local anim = self.anim
    local targets = {}
    if self.chosen then for _, m in ipairs(self.legal or {}) do if chess.from(m) == self.chosen then targets[chess.to(m)] = true end end end
    ui.frame(self.x - 3, self.y - 3, 8 * SQ + 6, 8 * SQ + 6, 0x5A4030, 0x3A2A20)
    local mated = pos:in_check() and pos.king[pos.side]
    for r = 0, 7 do
        for f = 0, 7 do
            local s = r * 16 + f
            local x, y = self:at(s)
            local c = (r + f) % 2 == 0 and DARK or LIGHT
            if self.last and (chess.from(self.last) == s or chess.to(self.last) == s) then c = mix(c, LAST, 0.6) end
            if self.marks[s] then c = mix(c, MARK, 0.55) end
            if s == mated then c = mix(c, CHECK, 0.75) end
            if s == self.chosen then c = SELECT end
            w:fill(x, y, SQ, SQ, c)
            if ui.focus == "board" and self.cursor == s and side then
                w:fill(x, y, SQ, 3, SELECT):fill(x, y + SQ - 3, SQ, 3, SELECT):fill(x, y, 3, SQ, SELECT):fill(x + SQ - 3, y, 3, SQ, SELECT)
            end
            local p = pos.b[s]
            if targets[s] and p ~= 0 then
                w:ellipse(x + SQ // 2, y + SQ // 2, SQ // 2 - 2, SQ // 2 - 2, DOT)
                w:ellipse(x + SQ // 2, y + SQ // 2, SQ // 2 - 6, SQ // 2 - 6, c)
            end
            if p ~= 0 and not (anim and anim.to == s) and not (self.drag and self.drag.from == s) then w:blit(images[p], x, y) end
            if targets[s] and p == 0 then w:ellipse(x + SQ // 2, y + SQ // 2, 9, 9, DOT) end
        end
    end
    for i = 0, 7 do
        local n = self.flip and 7 - i or i
        local fx, ry = self.x + i * SQ + SQ // 2 - 4, self.y + (7 - i) * SQ + SQ // 2 - 8
        ui.text(fx, self.y + 8 * SQ + 6, string.char(97 + n), ui.theme.text_dim, "small")
        ui.text(self.x - 18, ry, tostring(n + 1), ui.theme.text_dim, "small")
    end
    for _, a in ipairs(self.arrows) do
        local x1, y1 = self:at(a[1])
        local x2, y2 = self:at(a[2])
        arrow(w, x1 + SQ // 2, y1 + SQ // 2, x2 + SQ // 2, y2 + SQ // 2)
    end
    if anim then
        local t = math.min(1, (gfx.clock() - anim.start) / 160)
        local x1, y1 = self:at(anim.from)
        local x2, y2 = self:at(anim.to)
        local p = pos.b[anim.to]
        if p ~= 0 then w:blit(images[p], (x1 + (x2 - x1) * t) // 1 | 0, (y1 + (y2 - y1) * t) // 1 | 0) end
    end
    if self.drag then w:blit(images[pos.b[self.drag.from]], self.drag.x - SQ // 2, self.drag.y - SQ // 2) end
    if side then
        ui.area("board", self.x, self.y, 8 * SQ, 8 * SQ, function(e) return self:key(e) end, function(e) return self:mouse(e) end)
        if self.promoting then
            local x, y = self.x + 2 * SQ, self.y + 3 * SQ + SQ // 2
            ui.frame(x - 6, y - 6, 4 * SQ + 12, SQ + 12, 0xFFFFFF, 0x3A2A20)
            for i, k in ipairs { 5, 4, 3, 2 } do
                w:fill(x + (i - 1) * SQ, y, SQ, SQ, self.pick == i and SELECT or LIGHT)
                w:blit(images[k + side], x + (i - 1) * SQ, y)
            end
        end
    end
end

function Board:mine(s) local p = self.pos.b[s]; return p ~= 0 and p & 8 == self.side end

function Board:choose(s)
    self.chosen = s
    self.legal = s and self.pos:moves()
end

-- From the chosen square to s. True if that was a move.
function Board:go(s)
    local found = {}
    for _, m in ipairs(self.legal) do if chess.from(m) == self.chosen and chess.to(m) == s then found[#found + 1] = m end end
    if #found == 0 then return false end
    if #found > 1 then self.promoting, self.pick = found, 1       -- queen, rook, bishop, knight
    else self:choose(nil); self.move(found[1]) end
    return true
end

function Board:promote(i)
    local m = self.promoting[i]
    self.promoting = nil
    self:choose(nil)
    if m then self.move(m) end
end

function Board:mouse(e)
    if self.promoting then
        if e.kind == "press" then
            local SQ = M.SQ
            local i = (e.x - self.x - 2 * SQ) // SQ + 1
            local y = e.y - self.y - 3 * SQ - SQ // 2
            self:promote(y >= 0 and y < SQ and i >= 1 and i <= 4 and i | 0 or 0)
        end
        return true
    end
    local s = self:square(e.x, e.y)
    if e.kind == "press" then
        if not e.left or not s then return false end
        self.cursor = s
        if self.chosen and s ~= self.chosen and self:go(s) then return true end
        if self:mine(s) then
            self.again = self.chosen == s
            self:choose(s)
            self.start = { x = e.x, y = e.y }
        else self:choose(nil) end
        return true
    elseif e.kind == "move" then
        if not self.chosen or not self.start then return false end
        if not self.drag and math.abs(e.x - self.start.x) + math.abs(e.y - self.start.y) < 6 then return false end
        self.drag = { from = self.chosen, x = e.x, y = e.y }
        return true
    elseif e.kind == "release" then
        local drag, again = self.drag, self.again
        self.drag, self.start, self.again = nil, nil, nil
        if drag and s ~= drag.from then
            if not s or not self:go(s) then self:choose(nil) end
        elseif not drag and again then self:choose(nil) end
        return true
    end
    return false
end

local ARROWS = { [0x48] = { 0, 1 }, [0x50] = { 0, -1 }, [0x4b] = { -1, 0 }, [0x4d] = { 1, 0 } }
function Board:key(e)
    local d = ARROWS[e.scancode]
    if self.promoting then
        if d and d[1] ~= 0 then self.pick = (self.pick - 1 + d[1]) % 4 + 1
        elseif e.scancode == 0x1c or e.scancode == 0x39 then self:promote(self.pick)
        elseif e.scancode == 0x01 then self:promote(0) end
        return true
    end
    if d then
        local k = self.flip and -1 or 1
        local s = self.cursor + d[1] * k + d[2] * k * 16
        if s & 0x88 == 0 and s >= 0 then self.cursor = s end
        return true
    end
    if e.scancode == 0x1c or e.scancode == 0x39 then
        local s = self.cursor
        if self.chosen and s ~= self.chosen and self:go(s) then return true end
        self:choose(s ~= self.chosen and self:mine(s) and s or nil)
        return true
    end
    if e.scancode == 0x01 and self.chosen then self:choose(nil); return true end
    return false
end

return M
