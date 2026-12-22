-- myapp - a notepad for LeptOS in Lua, on MGF (LeptOS's widgets), made from
-- the devkit's lua-mgf template: a menu bar, a text editor, a status bar,
-- the system's file dialogs, and a question before unsaved work is lost.
-- The same app as the c-mgf template, written in Lua (devkit
-- lua/lua_api.md, "mgf").
--
-- Every MGF program has this shape: a window, widgets made inside their
-- parents (win:vbox(), col:textedit()...), handlers for their signals
-- (w:on("changed", fn)) and menu items, then mgf.run().
--
-- Its text is marked for translation: _("..."). make pot collects it into
-- locale/myapp.pot; a translation, locale/<lang>.po, goes into the pack,
-- and the user's language picks it (devkit lua/lua-apps.md).

local mgf = require "mgf"
local sys = require "sys"

local _ = sys.gettext("myapp")

local win = assert(mgf.window(_("My App"), 560, 400, "resizable"))
local bar = win:menubar()               -- across the top, by itself
local col = win:vbox():set_margins(0)
local editor = col:textedit(""):set_stretch(1)   -- it takes the room
local status = win:statusbar()            -- across the bottom, by itself

local filename, modified, loading = nil, false, false

local function show_status()
  local name = filename and filename:match("[^/]*$") or _("Untitled")
  status:message(("%s%s   %d %s"):format(modified and "*" or "", name,
                                       #editor:text(), _("bytes")))
end

local function set_text(text)
  loading = true
  editor:set_text(text)
  loading = false
  modified = false
  show_status()
end

-- Unsaved work: ask before it goes. true to go on.
local function may_discard()
  return not modified or mgf.message(win, "warning", "yesno", _("The text is not saved. Discard it?"))
end

local function save_to(path)
  local f = io.open(path, "wb")
  if not f then return false end
  local ok = f:write(editor:text())
  f:close()
  if not ok then return false end
  filename, modified = path, false
  show_status()
  return true
end

local function save_as()
  local path = mgf.save_file(win, ".txt,*")
  if path and not save_to(path) then
    mgf.message(win, "error", "ok", _("The file could not be saved."))
  end
end

local file = mgf.menu()
file:add(_("&New"), "Ctrl+N", function()
  if may_discard() then filename = nil; set_text("") end
end)
file:add(_("&Open..."), "Ctrl+O", function()
  if not may_discard() then return end
  local path = mgf.open_file(win, ".txt,*")
  if not path then return end
  local f = io.open(path, "rb")
  local text = f and f:read("a")
  if f then f:close() end
  if not text then
    mgf.message(win, "error", "ok", _("The file could not be read."))
    return
  end
  filename = path
  set_text(text)
end)
file:add(_("&Save"), "Ctrl+S", function()
  if not filename then save_as()
  elseif not save_to(filename) then mgf.message(win, "error", "ok", _("The file could not be saved.")) end
end)
file:add(_("Save &As..."), nil, save_as)
file:add_separator()
file:add(_("&Quit"), "Ctrl+Q", function()
  if may_discard() then win:close() end            -- closes without asking
end)
bar:add(_("&File"), file)

local help = mgf.menu()
help:add(_("&About"), nil, function()
  mgf.message(win, "info", "ok", _("My App: a notepad made with MGF."))
end)
bar:add(_("&Help"), help)

editor:on("changed", function()
  if loading then return end
  modified = true
  show_status()
end)

-- The close box (or Quit): w:cancel() keeps the window open.
win:on("close", function(w)
  if not may_discard() then w:cancel() end
end)

show_status()
editor:focus()
mgf.run()                               -- until the window closes
