-- screens.lua: what is on the window: the start page, a lesson, the board
-- with a lesson, a review or a game, and the progress page.

local app = require "app"
local sys = require "sys"
local ui = require "ui"
local board = require "board"
local chess = require "chess"
local lessons = require "lessons"
local trainer = require "trainer"
local game = require "freegame"
local _, ngettext = sys.gettext(app.name)

local M = { W = 960, H = 640 }
local W, H = M.W, M.H
local store, screen, brd

function M.setup(s) store = s; board.load() end
function M.current() return screen end

local function show(s)
    if screen and screen.leave then screen.leave() end
    store:save()
    screen = s
    ui.focus = s.focus
    app.redraw()
end

local home, lesson_page, play_setup, progress_page

local function header(w, title, back)
    local th = ui.theme
    w:fill(0, 0, W, H, th.window)
    if back then ui.button(16, 12, 90, 32, _("Back"), back, { key = "back" }) end
    ui.text(back and 124 or 24, 15, title, th.text, "title", W - 148)
    w:fill(0, 56, W, 1, th.outline)
    if store.problem then
        ui.text(24, H - 20, _("Your progress cannot be saved: %s"):format(store.problem), th.error, "small", W - 48)
    end
end

-- ---- Start page --------------------------------------------------------------
local function lesson_sub(l)
    local done, tests, best = 0, 0, 0
    for _i, line in ipairs(l.lines) do
        local p = store:lesson(line.key)
        if p.practised or p.tests > 0 then done = done + 1 end
        if p.tests > 0 then tests, best = tests + 1, best + p.best end
    end
    local s = _("%d of %d practised"):format(done, #l.lines)
    if tests > 0 then s = s .. ", " .. _("tests %d %%"):format(best // tests) end
    return s
end

function home()
    local subs, due = {}, trainer.due(store, os.time())
    for _i, l in ipairs(lessons.list) do subs[l.id] = lesson_sub(l) end
    show { draw = function(w)
        local th = ui.theme
        header(w, app.title)
        local x = { opening = 24, ending = 336 }
        local y = { opening = 108, ending = 108 }
        ui.text(24, 76, _("Openings"), th.text, "bold")
        ui.text(336, 76, _("Endings"), th.text, "bold")
        for _i, l in ipairs(lessons.list) do
            ui.button(x[l.kind], y[l.kind], 288, 72, l.title, function() lesson_page(l) end, { key = l.id, sub = subs[l.id] })
            y[l.kind] = y[l.kind] + 84
        end
        ui.text(648, 76, _("Practice"), th.text, "bold")
        ui.button(648, 108, 288, 72, _("Reviews"), function() M.review() end, { key = "reviews", primary = due > 0, off = due == 0,
            sub = due > 0 and ngettext("%d position is waiting", "%d positions are waiting", due):format(due)
                or _("Nothing is waiting today") })
        ui.button(648, 192, 288, 72, _("Play the computer"), play_setup, { key = "play", sub = _("A game, and what to learn from it") })
        ui.button(648, 276, 288, 72, _("Your progress"), progress_page, { key = "progress", sub = _("Weak points and past games") })
        ui.wrap(648, 372, 288, _("New here? Take the Italian Opening and then the mate with two rooks. Each line has three steps: watch it, practise it, take the test. What you get wrong comes back as a review."),
            th.text_dim)
        ui.text(648, 540, store.kind == "sqlite" and _("Progress: SQLite database") or _("Progress: file (SQLite is not installed)"), th.text_dim, "small")
    end }
end
M.home = home

-- ---- A lesson's page -----------------------------------------------------------
function lesson_page(l)
    lessons.prepare(l)
    local prog = {}
    for _i, line in ipairs(l.lines) do prog[line.key] = store:lesson(line.key) end
    local RH = #l.lines > 6 and 72 or 80            -- a line's height
    show { back = home, draw = function(w)
        local th = ui.theme
        header(w, l.title, home)
        local y = 76
        y = y + ui.wrap(24, y, 330, l.intro) + 14
        ui.text(24, y, _("Ideas"), th.text, "bold")
        y = y + 26
        for _i, s in ipairs(l.ideas) do
            w:ellipse(30, y + 8, 3, 3, th.accent)
            y = y + ui.wrap(44, y, 310, s) + 6
        end
        y = 76
        for _i, line in ipairs(l.lines) do
            local p = prog[line.key]
            ui.frame(380, y, 556, RH - 10, th.field)
            ui.text(394, y + RH // 2 - 28, line.name, th.text, "bold", line.goal and 390 or 270)
            local t = {}
            if line.side == "b" then t[1] = _("You are Black") end
            if p.practised then t[#t + 1] = line.goal and _("done") or _("practised") end
            if p.tests > 0 then t[#t + 1] = _("best test %d %%"):format(p.best) end
            ui.text(394, y + RH // 2 - 3, table.concat(t, ", "), th.text_dim, "small", 270)
            if line.goal then
                ui.button(810, y + RH // 2 - 22, 112, 34, _("Play"), function() M.ending(line) end, { key = line.key, primary = not p.practised })
            else
                local next_step = not p.watched and 1 or not p.practised and 2 or p.tests == 0 and 3
                for i, b in ipairs { { _("Watch"), M.watch }, { _("Practise"), M.practise }, { _("Test"), M.exam } } do
                    ui.button(674 + (i - 1) * 84, y + RH // 2 - 22, 78, 34, b[1], function() b[2](line) end,
                        { key = line.key .. i, primary = next_step == i })
                end
            end
            y = y + RH
        end
    end }
end

-- ---- With the board --------------------------------------------------------------
local BX, BY, PX, PW = 36, 76, 580, 356

-- The panel's text box: s.text in the colour of s.tone.
local TONE = { good = 0x3E8E41, bad = 0xC0392B, also = 0xB7791F }
local function say(s, text, tone) s.text, s.tone = text, tone end

local function panel(s, y, h)
    local th = ui.theme
    ui.frame(PX, y, PW, h, th.field)
    if s.tone then ui.window:fill(PX + 1, y + 1, 5, h - 2, TONE[s.tone]) end
    if s.text then ui.wrap(PX + 18, y + 12, PW - 34, s.text) end
end

-- Moves as text, up to ply n: "1. e4 e5 2. Nf3"
local function notation(sans, first_black)
    local t, no, black = {}, 1, first_black
    for i, x in ipairs(sans) do
        if not black then t[#t + 1] = no .. "." elseif i == 1 then t[#t + 1] = no .. "..." end
        t[#t + 1] = x
        if black then no = no + 1 end
        black = not black
    end
    return table.concat(t, " ")
end

-- The last lines of it that fit in h.
local function moves_box(y, h, text)
    local th = ui.theme
    ui.frame(PX, y, PW, h, th.window)
    while ui.wrap(0, 0, PW - 24, text, nil, "small", true) > h - 12 do
        local cut = text:find(" %d+%.", 8)
        if not cut then break end
        text = "... " .. text:sub(cut + 1)
    end
    ui.wrap(PX + 12, y + 7, PW - 24, text, th.text_dim, "small")
end

local function start_board(side, move)
    brd = board.new(BX, BY, move)
    brd.flip = side == 8
    return brd
end

local function sans_of(line, n)
    local t = {}
    for i = 1, n do t[i] = line.moves[i][1] end
    return notation(t, line.fen and line.fen:find(" b "))
end

-- Watching: step through the line and read.
function M.watch(line)
    local back = function() lesson_page(line.lesson) end
    lessons.prepare(line.lesson)
    local s = { at = 0, back = back, focus = "next" }
    local n = #line.moves
    local pos
    start_board(line.side == "w" and 0 or 8)
    local function go(i)
        if i < 0 or i > n then return end
        local forward = i == s.at + 1
        s.at = i
        pos = lessons.position(line, i + 1)
        local mv = line.moves[i]
        brd:show(mv and mv.marks, mv and mv.arrows)
        brd.anim, brd.last = nil, mv and mv.m
        if forward then brd:slide(mv.m) end
        if i == 0 then say(s, line.lesson.kind == "opening" and line.lesson.intro or _("Look at the position, then go on."))
        else say(s, mv[2] or _("A move you know from the other lines, or the natural reply.")) end
        if i == n then
            local p = store:lesson(line.key)
            p.watched = os.time()
            store:put_lesson(line.key, p)
            ui.focus = "practise"
        end
    end
    show(s)
    go(0)
    function s.draw(w)
        header(w, line.lesson.title .. ": " .. line.name, back)
        brd:draw(w, pos)
        local mv = line.moves[s.at]
        ui.text(PX, 76, mv and _("Move %d of %d: %s"):format(s.at, n, mv[1]) or _("The start"), ui.theme.text, "bold", PW)
        panel(s, 104, 260)
        moves_box(376, 110, sans_of(line, s.at))
        ui.button(PX, 500, 172, 38, _("< Back one"), function() go(s.at - 1) end, { key = "prev", off = s.at == 0 })
        ui.button(PX + 184, 500, 172, 38, _("Next >"), function() go(s.at + 1) end, { key = "next", primary = s.at < n, off = s.at == n })
        ui.button(PX, 550, PW, 38, _("Practise this line"), function() M.practise(line) end, { key = "practise", primary = s.at == n })
    end
    function s.key(e)
        if e.scancode == 0x4b then go(s.at - 1); return true end
        if e.scancode == 0x4d then go(s.at + 1); return true end
        if e.scancode == 0x47 then go(0); return true end
        if e.scancode == 0x4f then go(n); return true end
    end
end

-- Let the other side move, after a moment, for as long as it is its turn.
local function answer_loop(s, ses, after)
    local function step()
        if screen ~= s then return end
        if ses.done or ses:wanted() then return after() end
        local m, mv = ses:reply()
        if m then
            brd:slide(m)
            brd:show(mv and mv.marks, mv and mv.arrows)
            if mv and mv[2] then say(s, mv[2]) end
            return after()
        end
        app.after(30, step)                             -- the engine thinks
    end
    app.after(450, step)
end

local function hint(s, ses)
    local h = ses:hint()
    if not h then return end
    brd:clear()
    brd.marks[h.from] = true
    if h.to then brd.arrows[1] = { h.from, h.to } end
    say(s, h.text, "also")
    ui.focus, brd.cursor = "board", h.from
end

-- Practise and test
local function drill(line, test)
    local back = function() lesson_page(line.lesson) end
    local s = { back = back, focus = "board" }
    local ses = trainer.line(line, { store = store, test = test })
    local function turn()
        if ses.done then
            store:save()
            ui.focus = "again"
            if test then
                say(s, _("Your result: %d %%, %d of %d moves."):format(ses.percent, ses.right, ses.asked), ses.percent >= 80 and "good" or "also")
            elseif ses.mistakes == 0 then say(s, _("Without a mistake! Now try the test."), "good")
            else say(s, ngettext("Done, with %d mistake. The position will come back as a review.",
                "Done, with %d mistakes. The positions will come back as reviews.", ses.mistakes):format(ses.mistakes), "also") end
        elseif not ses:wanted() then answer_loop(s, ses, turn) end
    end
    start_board(ses.side, function(m)
        local mv = ses:wanted()
        local r = ses:try(m)
        brd:show()
        if r.kind == "right" or test and r.kind == "wrong" then
            brd:slide(mv.m)
            if r.kind == "right" and not test then brd:show(mv.marks, mv.arrows) end
            say(s, r.text or _("Right."), r.kind == "right" and "good" or "bad")
        else say(s, r.text, r.kind == "also" and "also" or "bad") end
        turn()
    end)
    show(s)
    say(s, test and _("The test: play the line from memory. There are no hints and no second try.")
        or _("Play the moves of this line. If you are stuck, ask for a hint."))
    turn()
    function s.draw(w)
        header(w, line.lesson.title .. ": " .. line.name, back)
        brd:draw(w, ses.pos, ses:wanted() and ses.side or nil)
        ui.text(PX, 76, ses.done and _("Finished") or ses:wanted() and _("Your move") or "...", ui.theme.text, "bold", PW)
        panel(s, 104, 260)
        moves_box(376, 110, sans_of(line, ses.ply - 1))
        if not test then ui.button(PX, 500, 172, 38, _("Hint"), function() hint(s, ses) end, { key = "hint", off = not ses:wanted() }) end
        ui.button(PX + 184, 500, 172, 38, _("Again"), function() drill(line, test) end, { key = "again", primary = ses.done })
        if test then ui.button(PX, 550, PW, 38, _("Practise this line"), function() drill(line) end, { key = "practise" })
        else ui.button(PX, 550, PW, 38, _("Take the test"), function() drill(line, true) end, { key = "test", primary = ses.done and ses.mistakes == 0 }) end
    end
end
function M.practise(line) drill(line, false) end
function M.exam(line) drill(line, true) end

-- An ending against the computer
function M.ending(line)
    local back = function() lesson_page(line.lesson) end
    local s = { back = back, focus = "board" }
    local ses = trainer.play(line, { store = store })
    local GOAL = { mate = _("Mate the king."), promote = _("Bring the pawn through and get a queen."),
        draw = _("Hold the draw for %d moves."):format(trainer.HOLD) }
    local function turn()
        if ses.done then store:save(); ui.focus = "again"; say(s, ses.text, ses.won and "good" or "bad")
        elseif not ses:wanted() then answer_loop(s, ses, turn) end
    end
    start_board(ses.side, function(m)
        local r = ses:try(m)
        brd:show()
        if r.kind == "right" then brd:slide(m); say(s, r.text or GOAL[line.goal], r.text and "also")
        else say(s, r.text .. " " .. _("The move is taken back."), "bad") end
        turn()
    end)
    show(s)
    say(s, GOAL[line.goal])
    function s.draw(w)
        header(w, line.lesson.title .. ": " .. line.name, back)
        brd:draw(w, ses.pos, ses:wanted() and ses.side or nil)
        ui.text(PX, 76, ses.done and _("Finished") or ses:wanted() and _("Your move") or _("The computer thinks ..."), ui.theme.text, "bold", PW)
        panel(s, 104, 260)
        ui.text(PX, 380, _("Moves: %d, mistakes and hints: %d"):format(ses.moves, ses.mistakes), ui.theme.text_dim)
        ui.button(PX, 500, 172, 38, _("Hint"), function() hint(s, ses) end, { key = "hint", off = not ses:wanted() })
        ui.button(PX + 184, 500, 172, 38, _("Again"), function() M.ending(line) end, { key = "again", primary = ses.done })
    end
    function s.leave() if ses.search then ses.search:close() end end
end

-- Reviews
function M.review()
    local s = { back = home, focus = "board" }
    local ses = trainer.review(store)
    if ses.done then return home() end
    local function begin()
        brd.flip = ses.side == 8
        brd.last = ses.ply > 1 and ses.line.moves[ses.ply - 1].m or nil
        brd:clear()
        ui.focus = "board"
        say(s, _("What do you play here?"))
    end
    local function next_card()
        ses:next()
        if ses.done then
            store:save()
            ui.focus = "back"
            say(s, _("All done: %d of %d right at once."):format(ses.right, #ses.queue), ses.mistakes == 0 and "good" or "also")
        else begin() end
    end
    start_board(ses.side, function(m)
        local mv = ses:wanted()
        local r = ses:try(m)
        brd:show()
        if r.kind == "right" then
            brd:slide(m)
            if m == mv.m then brd:show(mv.marks, mv.arrows) end
            say(s, r.text or _("Right."), "good")
            ui.focus = "next"
        else say(s, r.text, r.kind == "also" and "also" or "bad") end
    end)
    show(s)
    begin()
    function s.draw(w)
        header(w, _("Reviews"), home)
        brd:draw(w, ses.pos, ses:wanted() and ses.side or nil)
        ui.text(PX, 76, ses.done and _("Finished") or _("Position %d of %d"):format(ses.at, #ses.queue), ui.theme.text, "bold", PW)
        panel(s, 104, 260)
        if not ses.done then
            local l = ses.line
            ui.wrap(PX, 380, PW, l.key == "own" and l.name or l.lesson.title .. ": " .. l.name, ui.theme.text_dim)
        end
        ui.button(PX, 500, 172, 38, _("Hint"), function() hint(s, ses) end, { key = "hint", off = not ses:wanted() })
        ui.button(PX + 184, 500, 172, 38, _("Next >"), next_card, { key = "next", primary = ses.solved, off = not ses.solved })
    end
end

-- ---- A free game --------------------------------------------------------------------
local LEVELS = { _("Beginner"), _("Easy"), _("Medium"), _("Hard"), _("Strong") }

function play_setup()
    local o = { side = store:setting("side") or "w", level = store:setting("level") or 2, opening = store:setting("opening") or "" }
    if not LEVELS[o.level] then o.level = 2 end
    show { back = home, focus = "start", draw = function(w)
        local th = ui.theme
        header(w, _("Play the computer"), home)
        ui.text(24, 84, _("Level"), th.text, "bold")
        for i, name in ipairs(LEVELS) do
            ui.button(24 + (i - 1) * 126, 112, 116, 40, name, function() o.level = i end, { key = "level" .. i, on = o.level == i })
        end
        ui.text(24, 184, _("You play"), th.text, "bold")
        for i, c in ipairs { { "w", _("White") }, { "b", _("Black") } } do
            ui.button(24 + (i - 1) * 126, 212, 116, 40, c[2], function() o.side = c[1] end, { key = c[1], on = o.side == c[1] })
        end
        ui.text(24, 284, _("Opening"), th.text, "bold")
        ui.button(24, 312, 242, 40, _("Any"), function() o.opening = "" end, { key = "any", on = o.opening == "" })
        local i = 1
        for _i, l in ipairs(lessons.list) do
            if l.kind == "opening" then
                ui.button(24 + (i % 3) * 252, 312 + (i // 3) * 50, 242, 40, l.title, function() o.opening = l.id end, { key = l.id, on = o.opening == l.id })
                i = i + 1
            end
        end
        ui.wrap(24, 424, 746, _("With an opening chosen, the computer plays the moves of its lessons for as long as you do too."), th.text_dim)
        ui.button(24, 480, 242, 44, _("Start"), function()
            for k, v in pairs(o) do store:set(k, v) end
            M.game(o)
        end, { key = "start", primary = true })
    end }
end

function M.game(o)
    local s = { focus = "board" }
    local g = game.new { side = o.side, level = o.level, opening = lessons.byid[o.opening] }
    local look
    local ENDS = { stalemate = _("Stalemate: a draw."), material = _("Nobody can mate any more: a draw."),
        repetition = _("The same position three times: a draw."), fifty = _("Fifty moves without progress: a draw."),
        resign = _("You gave up.") }
    local function looking()
        if screen ~= s or not look then return end
        if look:step() then
            s.worst = look.list
            if #s.worst == 0 then say(s, s.verdict .. "\n" .. _("I found no big mistake of yours."), "good")
            else say(s, s.verdict .. "\n" .. _("Your biggest mistakes. Click one to see it; the better move is the arrow."), "also") end
            return
        end
        app.after(10, looking)
    end
    local function turn()
        if g.done then
            store:add_game(g:record(os.time()))
            store:save()
            local won = g.over == "mate" and g.pos.side ~= g.side
            s.verdict = g.over == "mate" and (won and _("Mate! You win.") or _("Mate: the computer wins.")) or ENDS[g.over]
            say(s, s.verdict .. "\n" .. _("Looking for what to learn from it ..."), won and "good" or nil)
            look = game.look(g)
            app.after(300, looking)
        elseif not g:wanted() then answer_loop(s, g, turn) end
    end
    local pos = function() return s.seen and s.seen.pos or g.pos end
    s.back = function()
        if g.done or #g.moves < 2 then return play_setup() end
        s.ask = true
        ui.focus = "stay"
    end
    function s.leave() g:resign(); if look then look:close() end end
    start_board(g.side, function(m)
        brd:show()
        g:try(m)
        brd:slide(m)
        say(s, nil)
        turn()
    end)
    show(s)
    turn()
    local function see(x)
        s.seen = { x = x, pos = chess.new(x.fen) }
        brd.anim, brd.last = nil, nil
        brd:clear()
        local m = s.seen.pos:parse(x.best)
        brd.arrows[1] = { chess.from(m), chess.to(m) }
    end
    function s.draw(w)
        local th = ui.theme
        header(w, _("Play the computer") .. ": " .. LEVELS[o.level], s.back)
        brd:draw(w, pos(), not s.ask and g:wanted() and g.side or nil)
        ui.text(PX, 76, g.done and g.result or g:wanted() and _("Your move") or _("The computer thinks ..."), th.text, "bold", PW)
        if s.ask then
            ui.frame(PX, 104, PW, 130, th.field)
            ui.wrap(PX + 18, 116, PW - 34, _("Leave the game? It will not be kept."))
            ui.button(PX + 18, 180, 150, 38, _("Play on"), function() s.ask = nil; ui.focus = "board" end, { key = "stay", primary = true })
            ui.button(PX + 184, 180, 150, 38, _("Leave"), play_setup, { key = "leave" })
        else panel(s, 104, 118) end
        if s.worst and #s.worst > 0 then
            local y = 234
            for i, x in ipairs(s.worst) do
                local no = ("%d.%s"):format((x.ply + 1) // 2, x.ply % 2 == 0 and ".." or "")
                ui.button(PX, y, PW, 48, _("%s %s?  Better: %s"):format(no, x.played, x.best), function() see(x) end,
                    { key = "worst" .. i, on = s.seen and s.seen.x == x, sub = x.loss >= 900 and _("It threw the game away")
                        or _("It cost about %.1f pawns"):format(x.loss / 100) })
                y = y + 56
            end
            ui.button(PX, y + 4, PW, 38, s.kept and _("They are among your reviews") or _("Practise them as reviews"), function()
                for _i, x in ipairs(s.worst) do
                    store:put_card(lessons.own_card(x.fen, x.best), { box = 0, due = os.time(), seen = 0, wrong = 0 })
                end
                s.kept = true
                store:save()
            end, { key = "keep", off = s.kept, primary = not s.kept })
        else moves_box(234, 252, notation(g.sans)) end
        if g.done then
            ui.button(PX, 550, PW, 38, _("New game"), play_setup, { key = "new" })
        else
            ui.button(PX, 500, 172, 38, _("Hint"), function()
                local h = g:hint()
                if h then brd:clear(); brd.arrows[1] = { h.from, h.to }; say(s, _("A good move is %s."):format(h.san), "also"); ui.focus = "board" end
            end, { key = "hint", off = not g:wanted() })
            ui.button(PX + 184, 500, 172, 38, _("Take back"), function()
                g:undo(); brd:clear(); brd.anim, brd.last = nil, g.moves[#g.moves]; say(s, nil); turn()
            end, { key = "undo", off = not g:wanted() or #g.moves < 2 })
            ui.button(PX, 550, PW, 38, _("Give up"), function() g:resign(); turn() end, { key = "resign", off = #g.moves < 2 or not g:wanted() })
        end
    end
end

-- ---- Progress ------------------------------------------------------------------------
function progress_page()
    local st, games = store:stats(os.time()), store:games(6)
    local function name(key)
        local line = lessons.line(key)
        return line and line.lesson.title .. ": " .. line.name or key == "own" and lessons.own_name or key
    end
    show { back = home, draw = function(w)
        local th = ui.theme
        header(w, _("Your progress"), home)
        if st.answers == 0 and #games == 0 then
            ui.wrap(24, 84, 600, _("Nothing yet. Practise a line, and your weak points will show here."), th.text_dim)
            return
        end
        local text = st.answers == 0 and "" or
            _("%d moves answered, %d %% right"):format(st.answers, 100 * (st.answers - st.wrong) // st.answers)
        if st.days then
            local n, wrong = 0, 0
            for _i, d in ipairs(st.days) do n, wrong = n + d.answers, wrong + d.wrong end
            if n > 0 then text = text .. ".  " .. _("The last 14 days: %d, %d %% right"):format(n, 100 * (n - wrong) // n) end
        end
        ui.text(24, 76, text, th.text, "text", W - 48)
        ui.text(24, 116, _("Weakest lines"), th.text, "bold")
        local y = 144
        for i = 1, math.min(7, #st.lessons) do
            local l = st.lessons[i]
            local line = lessons.line(l.lesson)
            ui.button(24, y, 440, 46, name(l.lesson), function() if line then lesson_page(line.lesson) else M.review() end end,
                { key = l.lesson, sub = _("%d of %d wrong"):format(l.wrong, l.answers) })
            y = y + 54
        end
        ui.text(496, 116, _("Mistakes you make most"), th.text, "bold")
        y = 144
        for i = 1, math.min(6, #st.mistakes) do
            local m = st.mistakes[i]
            local what = m.played == "?" and _("hint needed for %s"):format(m.wanted) or _("%s instead of %s"):format(m.played, m.wanted)
            ui.text(496, y, ("%s (%d)"):format(what, m.times), th.text, "text", 440)
            ui.text(496, y + 19, name(m.lesson), th.text_dim, "small", 440)
            y = y + 42
        end
        ui.text(496, 410, _("Last games"), th.text, "bold")
        y = 438
        for _i, g in ipairs(games) do
            ui.text(496, y, ("%s  %s  %s, %s"):format(os.date("%Y-%m-%d", g.time), g.result,
                g.side == "w" and _("White") or _("Black"), LEVELS[g.level] or "?"), th.text, "text", 440)
            y = y + 24
        end
    end }
end

-- ---- Events ------------------------------------------------------------------------------
function M.draw(w)
    ui.window = w
    ui.begin()
    screen.draw(w)
end
function M.key(e)
    if not e.pressed then return false end
    if screen.key and screen.key(e) then return true end
    if ui.key(e) then return true end
    if e.scancode == 0x01 then
        if screen.back then screen.back() else app.quit() end
        return true
    end
    return false
end
function M.leave() if screen and screen.leave then screen.leave() end end

return M
