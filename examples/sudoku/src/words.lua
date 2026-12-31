-- words: the game's text in the user's language (locale/), _ and ngettext.
local ok, sys = pcall(require, "sys")
if ok and sys.gettext then return { sys.gettext("sudoku") } end
return { function(s) return s end, function(one, many, n) return n == 1 and one or many end }
