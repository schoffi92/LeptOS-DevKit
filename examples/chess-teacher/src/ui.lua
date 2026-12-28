-- ui.lua: the little that the screens need: text that wraps, buttons, and a
-- focus that Tab and the arrows move. A screen draws everything anew each
-- time; the widgets of the last drawing get the clicks and keys.

local gfx = require "gfx"
local M = { widgets = {}, focus = nil }
local win, th
local fonts = {}

local DIR = "/usr/share/font/"
function M.setup(w)
    win = w
    for name, f in pairs { text = { "DejaVuSans.ttf", 15 }, bold = { "DejaVuSans-Bold.ttf", 15 }, title = { "DejaVuSans-Bold.ttf", 22 },
        small = { "DejaVuSans.ttf", 12 } } do
        local font, h = gfx.loadfont(DIR .. f[1], f[2])
        fonts[name] = { font = font, h = (h or 16) + 3 }
    end
    M.look()
end
function M.look(name)
    th = gfx.theme(name)
    M.theme = th
end

local function use(name)
    local f = fonts[name or "text"]
    win:setfont(f.font)
    return f.h
end

function M.width(s, font) use(font); return win:textwidth(s) end

-- One line, cut with "..." at width w. Returns the line's height.
function M.text(x, y, s, color, font, w)
    local h = use(font)
    if w and win:textwidth(s) > w then
        while #s > 0 and win:textwidth(s .. "...") > w do s = s:gsub("[^\128-\191][\128-\191]*$", "") end
        s = s .. "..."
    end
    win:text(x, y, s, color or th.text)
    return h
end

-- Text in lines no wider than w; the height it takes (drawn if not `dry`).
function M.wrap(x, y, w, s, color, font, dry)
    local h, y0 = use(font), y
    for par in (s .. "\n"):gmatch("(.-)\n") do
        local line = ""
        for word in par:gmatch("%S+") do
            local try = line == "" and word or line .. " " .. word
            if line ~= "" and win:textwidth(try) > w then
                if not dry then win:text(x, y, line, color or th.text) end
                y, line = y + h, word
            else line = try end
        end
        if not dry then win:text(x, y, line, color or th.text) end
        y = y + h
    end
    return y - y0
end

function M.frame(x, y, w, h, color, line)
    win:fill(x, y, w, h, line or th.outline)
    win:fill(x + 1, y + 1, w - 2, h - 2, color)
end

function M.begin() M.widgets = {} end

-- opt: key (keeps the focus between drawings; the label if missing), primary,
-- on (chosen), off (cannot be used), sub (a second, dim line), left
function M.button(x, y, w, h, label, fn, opt)
    opt = opt or {}
    local id = opt.key or label
    if not opt.off then
        M.widgets[#M.widgets + 1] = { id = id, x = x, y = y, w = w, h = h, fn = fn, keys = opt.keys, mouse = opt.mouse }
    end
    local main = opt.primary or opt.on
    local bg, fg = main and th.default_button or th.button, main and th.default_button_text or th.button_text
    if opt.off then fg = th.text_dim end
    if M.focus == id and not opt.off then
        win:fill(x - 3, y - 3, w + 6, h + 6, main and th.text or th.accent)
        if main then win:fill(x - 1, y - 1, w + 2, h + 2, th.window) end
        M.frame(x, y, w, h, bg, bg)
    else M.frame(x, y, w, h, bg) end
    local fh = fonts.text.h - 3
    if opt.sub then
        M.text(x + 12, y + h // 2 - fh - 1, label, fg, "bold", w - 24)
        M.text(x + 12, y + h // 2 + 3, opt.sub, main and fg or th.text_dim, "small", w - 24)
    else
        local tw = math.min(M.width(label), w - 12)
        M.text(opt.left and x + 12 or x + (w - tw) // 2, y + (h - fh) // 2, label, fg, "text", w - 12)
    end
end

-- Something else that takes keys and clicks (the board).
function M.area(id, x, y, w, h, keys, mouse)
    M.widgets[#M.widgets + 1] = { id = id, x = x, y = y, w = w, h = h, keys = keys, mouse = mouse }
end

local function current()
    for i, w in ipairs(M.widgets) do if w.id == M.focus then return w, i end end
end

-- True if something may have changed.
function M.mouse(e)
    local grab = M.grab
    if grab then
        for _, w in ipairs(M.widgets) do
            if w.id == grab then
                if e.kind == "release" then M.grab = nil end
                return w.mouse(e, w)
            end
        end
        M.grab = nil
    end
    if e.kind ~= "press" or not e.left then return false end
    for i = #M.widgets, 1, -1 do
        local w = M.widgets[i]
        if e.x >= w.x and e.x < w.x + w.w and e.y >= w.y and e.y < w.y + w.h then
            M.focus = w.id
            if w.mouse then M.grab = w.id; return w.mouse(e, w) end
            if w.fn then w.fn() end
            return true
        end
    end
    return false
end

local TAB, ENTER, SPACE = 0x0f, 0x1c, 0x39
local ARROWS = { [0x48] = { 0, -1 }, [0x50] = { 0, 1 }, [0x4b] = { -1, 0 }, [0x4d] = { 1, 0 } }

function M.key(e)
    if not e.pressed then return false end
    local w, i = current()
    if w and w.keys and w.keys(e) then return true end
    local n = #M.widgets
    if n == 0 then return false end
    if e.scancode == TAB then
        i = i and (i - 1 + (e.shift and -1 or 1)) % n + 1 or e.shift and n or 1
        M.focus = M.widgets[i].id
        return true
    end
    if (e.scancode == ENTER or e.scancode == SPACE) and w and w.fn then w.fn(); return true end
    local d = ARROWS[e.scancode]
    if d then
        -- The board is away while the other side moves: the focus waits for it.
        if not w and M.focus == "board" then return false end
        if not w then M.focus = M.widgets[1].id; return true end
        -- The nearest widget that way, sideways distance counting double.
        local best, near
        for _, o in ipairs(M.widgets) do
            local dx, dy = o.x + o.w / 2 - w.x - w.w / 2, o.y + o.h / 2 - w.y - w.h / 2
            local ahead, side = dx * d[1] + dy * d[2], math.abs(dx * d[2]) + math.abs(dy * d[1])
            if o ~= w and ahead > 4 then
                local dist = ahead + 2 * side
                if not near or dist < near then best, near = o, dist end
            end
        end
        if best then M.focus = best.id; return true end
    end
    return false
end

return M
