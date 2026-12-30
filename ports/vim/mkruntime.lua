-- mkruntime.lua DIR LIST OUT.tar - mkruntime.py's work, on LeptOS, which has
-- no Python: Vim's runtime files named in LIST (one a line, "./" before each)
-- as the archive leptos.c unpacks: ustar, only files.
local dir, list, out = arg[1], arg[2], assert(io.open(arg[3], "wb"))

local function octal(n, digits) return string.format("%0" .. digits .. "o\0", n) end

for line in io.lines(list) do
    local name = line:gsub("^%./", "")
    local f = assert(io.open(dir .. "/" .. name, "rb"))
    local data = f:read("a")
    f:close()
    local prefix = ""
    if #name > 99 then
        prefix, name = name:match("^(.*)/([^/]+)$")
        assert(#name <= 99 and #prefix <= 154, "too long a name")
    end
    local head = name .. ("\0"):rep(100 - #name) .. octal(420, 7) .. octal(0, 7) .. octal(0, 7)
        .. octal(#data, 11) .. octal(0, 11)
    local rest = "0" .. ("\0"):rep(100) .. "ustar\00000" .. ("\0"):rep(80) .. prefix .. ("\0"):rep(167 - #prefix)
    local sum = 8 * 32                      -- the checksum counts as spaces
    for i = 1, #head do sum = sum + head:byte(i) end
    for i = 1, #rest do sum = sum + rest:byte(i) end
    assert(#head == 148 and #rest == 356)
    out:write(head, octal(sum, 6), " ", rest, data, ("\0"):rep(-#data % 512))
end
out:write(("\0"):rep(1024))
assert(out:close())
