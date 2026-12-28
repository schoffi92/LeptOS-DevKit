-- lsqlite itself (ports/sqlite/lsqlite.c); run by run_host_tests.sh.
local test = require "test"
local has, lsqlite = pcall(require, "lsqlite")
local function db() return assert(lsqlite.open(":memory:")) end
test.case("lsqlite is built", function() test.ok(has, lsqlite) end)
if not has then return end
test.case("values go in and come out", function()
    local d = db()
    test.ok(d:exec("CREATE TABLE t (a, b); CREATE INDEX i ON t(a)"))
    local vals = { 1, -9007199254740993, 1.5, "", "text é", "nul\0in", true, math.mininteger }
    for i, v in ipairs(vals) do test.eq({ d:run("INSERT INTO t VALUES (?, ?)", i, v) }, { 1, i }) end
    d:run("INSERT INTO t VALUES (?, ?)", 100, nil)
    vals[7] = 1
    for i, r in ipairs(d:rows("SELECT a, b FROM t WHERE a < ? ORDER BY a", 50)) do test.eq(r, { a = i, b = vals[i] }) end
    test.eq(d:rows("SELECT * FROM t WHERE a = 100"), { { a = 100 } })
    test.eq(d:rows("SELECT * FROM t WHERE a = -1"), {})
    test.eq(d:run("DELETE FROM t"), 9)
    d:close(); d:close()
    test.raises(function() d:rows("SELECT 1") end, "closed")
end)
test.case("errors", function()
    local d = db()
    local ok, e = d:exec("CREATE TABEL t")
    test.eq(ok, nil); test.ok(e:find("syntax"))
    ok, e = d:rows("SELECT * FROM none")
    test.eq(ok, nil); test.ok(e:find("no such table"))
    d:exec("CREATE TABLE u (a UNIQUE)")
    d:run("INSERT INTO u VALUES (1)")
    ok, e = d:run("INSERT INTO u VALUES (1)")
    test.eq(ok, nil); test.ok(e:find("UNIQUE"))
    test.eq(d:rows("SELECT count(*) AS n FROM u")[1].n, 1, "works on after an error")
    test.raises(function() d:rows("SELECT ?") end, "1 parameters, 0 given")
    test.raises(function() d:run("SELECT 1; SELECT 2") end, "more than one")
    test.raises(function() d:run("  ") end, "no SQL")
    test.raises(function() d:run("SELECT ?", {}) end, "expected")
    ok, e = lsqlite.open("/no/such/dir/x.db")
    test.eq(ok, nil); test.ok(e:find("unable to open"))
end)
test.case("many databases, left to the collector; a deep query", function()
    for _ = 1, 300 do db():exec("CREATE TABLE t (a)") end
    collectgarbage(); collectgarbage()
    local d = db()
    test.eq(d:rows("SELECT " .. ("("):rep(90) .. "7" .. (")"):rep(90) .. " AS x")[1].x, 7)
    test.eq(d:rows("WITH RECURSIVE c(n) AS (SELECT 1 UNION ALL SELECT n+1 FROM c WHERE n < 50000) SELECT sum(n) AS s FROM c")[1].s, 1250025000)
end)
