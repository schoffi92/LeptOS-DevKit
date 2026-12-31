-- msgfmt.lua: compiles a translation, locale/<lang>.po, to the .mo that
-- gettext reads. For building on LeptOS, which has no msgfmt of its own:
--   lua tools/msgfmt.lua -o OUT.mo IN.po
-- Fuzzy, obsolete and empty entries are left out, as msgfmt does.
local out, from = arg[2], arg[3]
if arg[1] ~= "-o" or not from then
  io.stderr:write("usage: msgfmt.lua -o OUT.mo IN.po\n")
  os.exit(2)
end

local escapes = { n = "\n", t = "\t", r = "\r", ['"'] = '"', ["\\"] = "\\" }
local list, entry, field, number = {}, nil, nil, 0

local function finish()
  if entry and entry.msgid and not entry.fuzzy then
    local id, text = entry.msgid, entry.msgstr
    if entry.msgid_plural then
      id = id .. "\0" .. entry.msgid_plural
      text = table.concat(entry.forms, "\0")
    end
    if entry.msgctxt then id = entry.msgctxt .. "\4" .. id end
    if text and text:find("[^%z]") then list[#list + 1] = { id, text } end
  end
  entry, field = nil, nil
end

for raw in io.lines(from) do
  number = number + 1
  local line = raw:gsub("^%s+", ""):gsub("%s+$", "")
  local key, rest = line:match('^(msg[%l_%[%]%d]+)%s*(".*)$')
  if line == "" then
    finish()
  elseif line:sub(1, 1) == "#" then
    if entry and entry.msgstr then finish() end
    if line:find("^#,.*fuzzy") then
      entry = entry or { forms = {} }
      entry.fuzzy = true
    end
  elseif key or line:sub(1, 1) == '"' then
    if (key == "msgid" or key == "msgctxt") and entry and entry.msgstr then finish() end
    entry = entry or { forms = {} }
    local s = (rest or line):match('^"(.*)"$')
    if not s or not (key or field) then
      io.stderr:write(("%s:%d: not understood\n"):format(from, number))
      os.exit(1)
    end
    s = s:gsub("\\(.)", function(c) return escapes[c] or "\\" .. c end)
    local form = (key or field):match("^msgstr%[(%d+)%]$")
    field = key or field
    if form then
      form = tonumber(form) + 1
      entry.forms[form] = (key and "" or entry.forms[form]) .. s
      entry.msgstr = entry.forms[1]
    else
      entry[field] = (key and "" or entry[field]) .. s
    end
  else
    io.stderr:write(("%s:%d: not understood\n"):format(from, number))
    os.exit(1)
  end
end
finish()

table.sort(list, function(a, b) return a[1] < b[1] end)
local n = #list
local at = 28 + 16 * n                  -- the texts come after the two tables
local tables, texts = { {}, {} }, {}
for k = 1, 2 do
  for _, e in ipairs(list) do
    tables[k][#tables[k] + 1] = string.pack("<I4I4", #e[k], at)
    texts[#texts + 1] = e[k] .. "\0"
    at = at + #e[k] + 1
  end
end
local f = assert(io.open(out, "wb"))
assert(f:write(string.pack("<I4I4I4I4I4I4I4", 0x950412de, 0, n, 28, 28 + 8 * n, 0, 28 + 16 * n),
               table.concat(tables[1]), table.concat(tables[2]), table.concat(texts)))
assert(f:close())
