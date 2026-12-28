-- The part of LeptOS's require "test" that the tests here use.
local T = { cases = {} }
local function diff(a, b, at)
    if type(a) == "table" and type(b) == "table" then
        for k, v in pairs(a) do local d = diff(v, b[k], at .. "." .. tostring(k)); if d then return d end end
        for k, v in pairs(b) do if a[k] == nil then return ("%s.%s: got nil, want %s"):format(at, k, tostring(v)) end end
    elseif a ~= b then return ("%s: got %s, want %s"):format(at, tostring(a), tostring(b)) end
end
function T.case(name, fn) T.cases[#T.cases + 1] = { name, fn } end
function T.eq(a, b, what) local d = diff(a, b, ""); if d then error((what and what .. " " or "") .. d, 2) end end
function T.ok(c, what) if not c then error(what or "not true", 2) end end
function T.near(a, b, e) if math.abs(a - b) > (e or 1e-9) then error(a .. " is not near " .. b, 2) end end
function T.raises(fn, text)
    local ok, e = pcall(fn)
    if ok or text and not tostring(e):find(text, 1, true) then error("no such error: " .. tostring(e), 2) end
end
function T.fail(what) error(what or "failed", 2) end
return T
