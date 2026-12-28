-- store_file.lua: progress in a plain Lua data file, for when SQLite is not
-- installed. The same functions as store_sqlite.lua. It keeps totals, not
-- every answer.
--
-- The file is read as data, in an empty environment, and written beside the
-- old one first, so that a power cut leaves one of the two.

local M = {}
local S = {}
S.__index = S
S.kind = "file"

local function quote(v)
    if type(v) == "string" then return ("%q"):format(v):gsub("\\\n", "\\n") end
    if type(v) == "table" then
        local keys, t = {}, {}
        for k in pairs(v) do keys[#keys + 1] = k end
        table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
        for _, k in ipairs(keys) do t[#t + 1] = "[" .. quote(k) .. "]=" .. quote(v[k]) end
        return "{" .. table.concat(t, ",") .. "}"
    end
    return tostring(v)
end

local function read(path)
    local f = io.open(path, "rb")
    if not f then return nil end
    local text = f:read("a")
    f:close()
    local fn = load(text, "=progress", "t", {})
    local ok, t = pcall(fn or error)
    if ok and type(t) == "table" and t.format == 1 then return t end
    return nil, "damaged"
end

local PARTS = { "cards", "lessons", "mistakes", "games", "settings" }

function M.open(dir)
    local path = dir .. "/progress.lua"
    local d, e = read(path)
    if not d then
        local n = read(path .. ".new")
        if n then d = n
        elseif e then os.rename(path, path .. ".damaged") end    -- kept, for somebody to look at
    end
    d = d or { format = 1 }
    for _, k in ipairs(PARTS) do if type(d[k]) ~= "table" then d[k] = {} end end
    return setmetatable({ path = path, d = d, dirty = false }, S), e
end

function S:save()
    if not self.dirty then return true end
    local f, e = io.open(self.path .. ".new", "wb")
    if not f then return nil, e end
    local t = { "return {format=1" }
    for _, k in ipairs(PARTS) do
        t[#t + 1] = ",\n" .. k .. "={\n"
        local keys = {}
        for key in pairs(self.d[k]) do keys[#keys + 1] = key end
        table.sort(keys, function(a, b)
            if type(a) == type(b) then return a < b end
            return type(a) == "number"
        end)
        for _, key in ipairs(keys) do t[#t + 1] = "[" .. quote(key) .. "]=" .. quote(self.d[k][key]) .. ",\n" end
        t[#t + 1] = "}"
    end
    t[#t + 1] = "}\n"
    local ok, e2 = f:write(table.concat(t))
    local ok2, e3 = f:close()
    if not (ok and ok2) then os.remove(self.path .. ".new"); return nil, e2 or e3 end
    ok, e = os.rename(self.path .. ".new", self.path)
    if not ok then
        os.remove(self.path)
        ok, e = os.rename(self.path .. ".new", self.path)
        if not ok then return nil, e end
    end
    self.dirty = false
    return true
end

local function copy(t)
    if type(t) ~= "table" then return t end
    local c = {}
    for k, v in pairs(t) do c[k] = copy(v) end
    return c
end

function S:card(id) return copy(self.d.cards[id]) end
function S:put_card(id, c) self.d.cards[id] = copy(c); self.dirty = true end
function S:due(now)
    local t = {}
    for id, c in pairs(self.d.cards) do if c.due <= now then t[#t + 1] = id end end
    local cards = self.d.cards
    table.sort(t, function(a, b)
        if cards[a].due ~= cards[b].due then return cards[a].due < cards[b].due end
        return a < b
    end)
    return t
end

function S:lesson(id) return copy(self.d.lessons[id]) or { answers = 0, wrong = 0, tests = 0 } end
function S:put_lesson(id, l) self.d.lessons[id] = copy(l); self.dirty = true end

-- An answer: { time =, lesson =, card =, right =, played =, wanted = }
function S:answer(a)
    local l = self:lesson(a.lesson)
    l.answers, l.wrong = l.answers + 1, l.wrong + (a.right and 0 or 1)
    self:put_lesson(a.lesson, l)
    if not a.right then
        local k = a.card .. " " .. a.played
        local m = self.d.mistakes[k] or { lesson = a.lesson, card = a.card, played = a.played, wanted = a.wanted, times = 0 }
        m.times = m.times + 1
        self.d.mistakes[k] = m
    end
end

function S:add_game(g) table.insert(self.d.games, copy(g)); self.dirty = true end
function S:games(max)
    local t = {}
    for i = #self.d.games, math.max(1, #self.d.games - (max or 20) + 1), -1 do t[#t + 1] = copy(self.d.games[i]) end
    return t
end

function S:setting(k) return self.d.settings[k] end
function S:set(k, v) self.d.settings[k] = v; self.dirty = true end

-- { lessons = the weakest first, mistakes = the most frequent first,
--   answers =, wrong =, days = nil: only SQLite has the history }
function S:stats()
    local s = { lessons = {}, mistakes = {}, answers = 0, wrong = 0 }
    for id, l in pairs(self.d.lessons) do
        s.answers, s.wrong = s.answers + l.answers, s.wrong + l.wrong
        if l.answers > 0 then s.lessons[#s.lessons + 1] = { lesson = id, answers = l.answers, wrong = l.wrong } end
    end
    for _, m in pairs(self.d.mistakes) do s.mistakes[#s.mistakes + 1] = copy(m) end
    M.sort(s)
    return s
end

function M.sort(s)
    table.sort(s.lessons, function(a, b)
        local x, y = a.wrong / a.answers, b.wrong / b.answers
        if x ~= y then return x > y end
        return a.lesson < b.lesson
    end)
    table.sort(s.mistakes, function(a, b)
        if a.times ~= b.times then return a.times > b.times end
        if a.card ~= b.card then return a.card < b.card end
        return a.played < b.played
    end)
    for i = #s.mistakes, 11, -1 do s.mistakes[i] = nil end
end

-- Everything, for store_sqlite's import.
function S:export() return self.d end
function S:close() return self:save() end

return M
