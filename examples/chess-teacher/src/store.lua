-- store.lua: the learner's progress: in SQLite if it is there, else in a
-- file. When SQLite is installed later, what the file has is taken over once.

local M = {}

-- What to go on with when the disk is full or the database damaged: the app
-- must not end in the middle of a lesson. store.problem has the reason.
local REST = {
    due = function() return {} end, games = function() return {} end,
    lesson = function() return { tests = 0, answers = 0, wrong = 0 } end,
    stats = function() return { lessons = {}, mistakes = {}, answers = 0, wrong = 0 } end,
}
function M.guard(s)
    return setmetatable({ kind = s.kind }, { __index = function(g, name)
        local f = s[name]
        if type(f) ~= "function" then return f end
        local function call(_, ...)
            local r = table.pack(pcall(f, s, ...))
            if r[1] and not (name == "save" and r[2] == nil) then return table.unpack(r, 2, r.n) end
            g.problem = tostring(r[1] and r[3] or r[2])
            if REST[name] then return REST[name]() end
        end
        rawset(g, name, call)
        return call
    end })
end

-- The store, and a text if something is wrong that the user should know.
function M.open(dir)
    local file = require "store_file"
    local db, e = require("store_sqlite").open(dir)
    if not db then
        local s, damaged = file.open(dir)
        if damaged then return s, "damaged" end
        return s, e ~= "no lsqlite" and e or nil
    end
    if db.new then
        local f = io.open(dir .. "/progress.lua", "rb")
        if f then
            f:close()
            local ok, err = db:import(file.open(dir):export())
            if not ok then
                db:close()
                os.remove(dir .. "/progress.db")
                return (file.open(dir)), err
            end
            os.rename(dir .. "/progress.lua", dir .. "/progress.lua.imported")
        end
    end
    return db
end

return M
