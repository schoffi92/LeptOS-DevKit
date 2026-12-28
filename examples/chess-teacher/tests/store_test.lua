local test = require "test"
local store_file = require "store_file"
local store_sqlite = require "store_sqlite"
local store = require "store"
local srs = require "srs"
local has = pcall(require, "lsqlite")

local dir = os.tmpname()
os.remove(dir)
local ok, sys = pcall(require, "sys")
if ok then assert(sys.mkdir(dir)) else os.execute("mkdir '" .. dir .. "'") end
local function clean()
    for _, f in ipairs { "progress.lua", "progress.lua.new", "progress.lua.damaged", "progress.lua.imported", "progress.db" } do
        os.remove(dir .. "/" .. f)
    end
end
local NOW = 1800000000

local function fill(s)
    s:put_card("italian/main/3", { box = 1, due = NOW - 10, seen = 2, wrong = 1 })
    s:put_card("italian/main/5", { box = 2, due = NOW + 10, seen = 2, wrong = 0 })
    s:put_card("vienna/main/1", { box = 1, due = NOW - 20, seen = 1, wrong = 0 })
    local l = s:lesson("italian/main")
    l.watched, l.tests, l.best, l.last = NOW, 2, 90, 70
    s:put_lesson("italian/main", l)
    for i = 1, 3 do
        s:answer { time = NOW - i * 86400, lesson = "italian/main", card = "italian/main/3", right = i == 1, played = "Nc3", wanted = "c3" }
    end
    s:answer { time = NOW, lesson = "vienna/main", card = "vienna/main/1", right = true, played = "e4", wanted = "e4" }
    s:add_game { time = NOW, side = "w", level = 2, result = "1-0", opening = "italian", moves = "e4 e5" }
    s:add_game { time = NOW + 1, side = "b", level = 3, result = "0-1", moves = "d4 \"d5\"\nx" }
    s:set("level", 3); s:set("name", "O'Neill \\ \"é\"")
end
local function check(s)
    test.eq(s:card("italian/main/3"), { box = 1, due = NOW - 10, seen = 2, wrong = 1 })
    test.eq(s:card("none"), nil)
    test.eq(s:due(NOW), { "vienna/main/1", "italian/main/3" })
    test.eq(s:lesson("italian/main"), { watched = NOW, tests = 2, best = 90, last = 70, answers = 3, wrong = 2 })
    test.eq(s:lesson("none"), { tests = 0, answers = 0, wrong = 0 })
    local st = s:stats()
    test.eq(st, { answers = 4, wrong = 2,
        lessons = { { lesson = "italian/main", answers = 3, wrong = 2 }, { lesson = "vienna/main", answers = 1, wrong = 0 } },
        mistakes = { { lesson = "italian/main", card = "italian/main/3", played = "Nc3", wanted = "c3", times = 2 } } })
    test.eq(s:games(), { { time = NOW + 1, side = "b", level = 3, result = "0-1", moves = "d4 \"d5\"\nx" },
        { time = NOW, side = "w", level = 2, result = "1-0", opening = "italian", moves = "e4 e5" } })
    test.eq(#s:games(1), 1)
    test.eq(s:setting("level"), 3)
    test.eq(s:setting("name"), "O'Neill \\ \"é\"")
    test.eq(s:setting("none"), nil)
end

for _, k in ipairs { { "file", store_file }, { "sqlite", has and store_sqlite } } do
    if k[2] then
        test.case(k[1] .. ": kept after closing", function()
            clean()
            local s = assert(k[2].open(dir))
            fill(s); check(s)
            test.ok(s:close())
            s = assert(k[2].open(dir))
            check(s)
            s:close()
        end)
    end
end

test.case("file: a damaged file is set aside, an unfinished save is used", function()
    clean()
    local f = io.open(dir .. "/progress.lua", "w"); f:write("return {format=1, cards={"); f:close()
    local s, e = store.open(dir)
    if not has then test.eq(e, "damaged"); test.eq(s:due(NOW), {}) end
    s:close()
    clean()
    s = store_file.open(dir); fill(s); s:close()
    os.rename(dir .. "/progress.lua", dir .. "/progress.lua.new")
    check(store_file.open(dir))
end)

test.case("file: nothing in it is run", function()
    clean()
    local f = io.open(dir .. "/progress.lua", "w")
    f:write("os.remove('x') return {format=1}"); f:close()
    test.eq(select(2, store_file.open(dir)), "damaged")
end)

if has then
    test.case("sqlite installed later: the file is taken over once", function()
        clean()
        local s = store_file.open(dir); fill(s); s:close()
        s = store.open(dir)
        test.eq(s.kind, "sqlite"); check(s)
        s:set("level", 5); s:close()
        s = store.open(dir)
        test.eq(s:setting("level"), 5)
        test.eq(io.open(dir .. "/progress.lua"), nil)
        s:close()
    end)
    test.case("sqlite: answers by day", function()
        clean()
        local s = store.open(dir); fill(s)
        local d = s:stats(NOW).days
        test.eq(#d, 14)
        test.eq({ d[14], d[13], d[12], d[11], d[10] }, { { answers = 1, wrong = 0 }, { answers = 1, wrong = 0 },
            { answers = 1, wrong = 1 }, { answers = 1, wrong = 1 }, { answers = 0, wrong = 0 } })
        s:close()
    end)
    test.case("sqlite: a database from a newer app is left alone", function()
        clean()
        local db = require("lsqlite").open(dir .. "/progress.db")
        db:exec("PRAGMA user_version = 9"); db:close()
        local s, e = store.open(dir)
        test.eq(s.kind, "file"); test.ok(e:find("newer"))
    end)
else
    test.case("without SQLite the store is a file", function()
        clean()
        local s, e = store.open(dir)
        test.eq({ s.kind, e }, { "file" })
    end)
end

test.case("reviews: right answers wait longer, a wrong one comes back at once", function()
    local c, now, days = nil, NOW, {}
    for i = 1, 7 do
        c = srs.answer(c, true, now)
        days[i] = (c.due - now) // 86400
        now = c.due
    end
    test.eq(days, { 1, 3, 7, 16, 35, 90, 90 })
    local e = srs.answer(c, true, now + 5)
    test.eq({ e.due - now - 5, e.box, e.seen }, { 90 * 86400, 6, 8 }, "on its day")
    test.eq(srs.answer(e, true, now + 86400).due, e.due, "before its day: not pushed away")
    c = srs.answer(c, false, now)
    test.eq({ c.box, c.due, c.wrong }, { 0, now, 1 })
    c = srs.answer(c, true, now + 60)
    test.eq(c.due, now + 60 + 86400)
    os.remove(dir)
end)
clean()
