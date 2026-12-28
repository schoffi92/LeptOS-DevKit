-- store_sqlite.lua: progress in a SQLite database, if the lsqlite pack is
-- installed. The same functions as store_file.lua, and every answer kept.

local sorter = require "store_file"
local M = {}
local S = {}
S.__index = S
S.kind = "sqlite"

local SCHEMA = [[
CREATE TABLE IF NOT EXISTS cards (id TEXT PRIMARY KEY, box INTEGER NOT NULL, due INTEGER NOT NULL,
    seen INTEGER NOT NULL, wrong INTEGER NOT NULL) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS cards_due ON cards (due);
CREATE TABLE IF NOT EXISTS lessons (id TEXT PRIMARY KEY, watched INTEGER, practised INTEGER,
    tests INTEGER NOT NULL, best INTEGER, last INTEGER) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS answers (time INTEGER, lesson TEXT NOT NULL, card TEXT NOT NULL, right INTEGER NOT NULL,
    played TEXT, wanted TEXT, times INTEGER NOT NULL DEFAULT 1);
CREATE INDEX IF NOT EXISTS answers_lesson ON answers (lesson, right);
CREATE TABLE IF NOT EXISTS games (id INTEGER PRIMARY KEY, time INTEGER NOT NULL, side TEXT NOT NULL,
    level INTEGER NOT NULL, result TEXT NOT NULL, opening TEXT, moves TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value) WITHOUT ROWID;
]]

function M.open(dir)
    local ok, lsqlite = pcall(require, "lsqlite")
    if not ok then return nil, "no lsqlite" end
    local db, e = lsqlite.open(dir .. "/progress.db")
    if not db then return nil, e end
    local self = setmetatable({ db = db }, S)
    local v
    v, e = db:rows("PRAGMA user_version")
    if not v then db:close(); return nil, e end
    if v[1].user_version > 1 then db:close(); return nil, "made by a newer version of this app" end
    if v[1].user_version == 0 then
        ok, e = db:exec("BEGIN IMMEDIATE;" .. SCHEMA .. "PRAGMA user_version = 1; COMMIT")
        if not ok then db:exec("ROLLBACK"); db:close(); return nil, e end
        self.new = true
    end
    return self
end

local function must(v, e, lvl)
    if not v then error("the progress database: " .. tostring(e), 0) end
    return v, e, lvl
end
function S:run(...) return must(self.db:run(...)) end
function S:rows(...) return must(self.db:rows(...)) end

-- Take over what store_file kept: all of it, or nothing.
function S:import(d)
    must(self.db:exec("BEGIN IMMEDIATE"))
    local ok, e = pcall(function()
        for id, c in pairs(d.cards) do self:put_card(id, c) end
        local wrong = {}
        for _, m in pairs(d.mistakes) do
            self:run("INSERT INTO answers VALUES (NULL, ?, ?, 0, ?, ?, ?)", m.lesson, m.card, m.played, m.wanted, m.times)
            wrong[m.lesson] = (wrong[m.lesson] or 0) + m.times
        end
        for id, l in pairs(d.lessons) do
            self:put_lesson(id, l)
            local right = l.answers - l.wrong
            if right > 0 then self:run("INSERT INTO answers VALUES (NULL, ?, '', 1, NULL, NULL, ?)", id, right) end
            local rest = l.wrong - (wrong[id] or 0)
            if rest > 0 then self:run("INSERT INTO answers VALUES (NULL, ?, '', 0, NULL, NULL, ?)", id, rest) end
        end
        for _, g in ipairs(d.games) do self:add_game(g) end
        for k, v in pairs(d.settings) do self:set(k, v) end
    end)
    if ok then ok, e = self.db:exec("COMMIT") end
    if not ok then self.db:exec("ROLLBACK"); return nil, e end
    return true
end

function S:card(id) return self:rows("SELECT box, due, seen, wrong FROM cards WHERE id = ?", id)[1] end
function S:put_card(id, c)
    self:run("INSERT OR REPLACE INTO cards VALUES (?, ?, ?, ?, ?)", id, c.box, c.due, c.seen, c.wrong)
end
function S:due(now)
    local t = {}
    for i, r in ipairs(self:rows("SELECT id FROM cards WHERE due <= ? ORDER BY due, id", now)) do t[i] = r.id end
    return t
end

function S:lesson(id)
    local l = self:rows("SELECT watched, practised, tests, best, last FROM lessons WHERE id = ?", id)[1] or { tests = 0 }
    local a = self:rows("SELECT total(times) AS n, total(times * (right = 0)) AS w FROM answers WHERE lesson = ?", id)[1]
    l.answers, l.wrong = a.n // 1 | 0, a.w // 1 | 0
    return l
end
function S:put_lesson(id, l)
    self:run("INSERT OR REPLACE INTO lessons VALUES (?, ?, ?, ?, ?, ?)", id, l.watched, l.practised, l.tests, l.best, l.last)
end

function S:answer(a)
    self:run("INSERT INTO answers VALUES (?, ?, ?, ?, ?, ?, 1)", a.time, a.lesson, a.card, a.right, a.played, a.wanted)
end

function S:add_game(g)
    self:run("INSERT INTO games VALUES (NULL, ?, ?, ?, ?, ?, ?)", g.time, g.side, g.level, g.result, g.opening, g.moves)
end
function S:games(max)
    return self:rows("SELECT time, side, level, result, opening, moves FROM games ORDER BY id DESC LIMIT ?", max or 20)
end

function S:setting(k) local r = self:rows("SELECT value FROM settings WHERE key = ?", k)[1]; return r and r.value end
function S:set(k, v)
    if type(v) == "boolean" then v = v and 1 or 0 end
    self:run("INSERT OR REPLACE INTO settings VALUES (?, ?)", k, v)
end

function S:stats(now)
    local s = { answers = 0, wrong = 0 }
    s.lessons = self:rows([[SELECT lesson, sum(times) AS answers, sum(times * (right = 0)) AS wrong
        FROM answers GROUP BY lesson]])
    for _, l in ipairs(s.lessons) do s.answers, s.wrong = s.answers + l.answers, s.wrong + l.wrong end
    s.mistakes = self:rows([[SELECT lesson, card, played, wanted, sum(times) AS times FROM answers
        WHERE right = 0 AND played IS NOT NULL GROUP BY card, played ORDER BY times DESC, card, played LIMIT 10]])
    sorter.sort(s)
    if now then
        -- the last 14 days, today last
        s.days = {}
        for i = 1, 14 do s.days[i] = { answers = 0, wrong = 0 } end
        for _, r in ipairs(self:rows([[SELECT (? - time) / 86400 AS ago, count(*) AS answers, sum(right = 0) AS wrong
            FROM answers WHERE time > ? - 14 * 86400 AND time <= ? GROUP BY ago]], now, now, now)) do
            s.days[14 - r.ago] = { answers = r.answers, wrong = r.wrong }
        end
    end
    return s
end

function S:save() return true end
function S:close() return self.db:close() end

return M
