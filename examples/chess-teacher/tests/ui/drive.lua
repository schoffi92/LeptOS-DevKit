-- drive.lua PART: runs main.lua and uses it as a person would: it clicks what
-- is drawn, presses keys, waits for the answers, and looks at what is saved.
local app = require "app"
local gfx = require "gfx"
local chess = require "chess"
local lessons = require "lessons"
local ui = require "ui"
local board = require "board"
local part = arg[1]
io.stdout:setvbuf("no")

local brd, win
local new_board, open = board.new, gfx.open
board.new = function(...) brd = new_board(...); return brd end
gfx.open = function(...) win = open(...); return win end
math.randomseed(7)

local co
local function wait(ms) app.after(ms, function() local ok, e = coroutine.resume(co); if not ok then print("FAIL " .. debug.traceback(co, e)); os.exit(1) end end); coroutine.yield() end
local function check(c, what) print((c and "PASS " or "FAIL ") .. what); if not c then os.exit(1) end end
local function event(e) app[e.type == "key" and "on_key" or "on_mouse"](e); app.redraw(); wait(40) end
local function press(code, shift)
    event { type = "key", scancode = code, pressed = true, shift = shift or false, ctrl = false, alt = false }
    event { type = "key", scancode = code, pressed = false, shift = false, ctrl = false, alt = false }
end
local function mouse(kind, x, y) event { type = "mouse", kind = kind, x = x, y = y, left = kind ~= "release" } end
local function widget(id) for _, w in ipairs(ui.widgets) do if w.id == id then return w end end end
local function click(id)
    local w = widget(id)
    check(w, "there is a button " .. id)
    mouse("press", w.x + w.w // 2, w.y + w.h // 2)
    mouse("release", w.x + w.w // 2, w.y + w.h // 2)
end
local function middle(s) local x, y = brd:at(s); return x + 32, y + 32 end
local function move_mouse(m, drag)
    local x, y = middle(chess.from(m))
    mouse("press", x, y)
    if not drag then mouse("release", x, y) end
    x, y = middle(chess.to(m))
    if drag then mouse("move", x, y) else mouse("press", x, y) end
    mouse("release", x, y)
end
local function move_keys(m)
    for _, s in ipairs { chess.from(m), chess.to(m) } do
        for _ = 1, 20 do
            local k = brd.flip and -1 or 1
            local dx, dy = ((s & 7) - (brd.cursor & 7)) * k, ((s >> 4) - (brd.cursor >> 4)) * k
            if dx == 0 and dy == 0 then break end
            press(dx > 0 and 0x4d or dx < 0 and 0x4b or dy > 0 and 0x48 or 0x50)
        end
        press(0x1c)
    end
end
local function my_turn(id)
    for _ = 1, 200 do
        if widget("board") then return true end
        if id and ui.focus == id then return false end
        wait(50)
    end
    check(false, "the other side answers within 10 s")
end
local function shot(name) wait(250); 
    -- the simulator has no desktop to say which window is active: the screen
    local img, e = gfx.screenshot("screen")
    check(img, "a picture, " .. name .. " " .. tostring(e or ""))
    img:savepng("/tmp/" .. part .. "-" .. name .. ".png")
end
local function progress()
    local f = assert(io.open(app.data_dir() .. "/progress.lua"))
    local t = load(f:read("a"), "p", "t", {})()
    f:close()
    return t
end

local PARTS = {}

function PARTS.practise()
    shot "home"
    click "italian"; shot "lesson"
    local line = lessons.line("italian/piano")
    click "italian/piano1"
    for _ = 1, 5 do click "next" end
    shot "watch"
    for _ = 6, #line.moves do press(0x4d) end
    check(progress and ui.focus == "practise", "watched to the end")
    click "practise"
    -- a wrong move by dragging, a hint, then the whole line
    my_turn(); move_mouse(brd.pos:parse("a4"), true)
    check(brd.pos.n == 0, "a wrong move is not played")
    shot "wrong"
    click "hint"; check(ui.focus == "board", "back to the board"); click "hint"; shot "hint"
    for i, mv in ipairs(line.moves) do
        if mv.mine then
            check(my_turn(), "turn " .. i)
            check(brd.pos.n == i - 1, "at move " .. i)
            move_mouse(mv.m, i % 4 == 1)
        end
    end
    wait(300); shot "done"
    check(ui.focus == "again", "the line is finished")
    local p = progress()
    check(p.lessons["italian/piano"].practised and p.lessons["italian/piano"].wrong == 1, "saved: practised, one wrong")
    check(p.lessons["italian/piano"].watched, "saved: watched")
    click "back"; click "back"
    check(widget("reviews"), "a review is waiting")
    click "reviews"; shot "review"
    my_turn(); move_mouse(brd.pos:parse("e4"))
    click "next"; shot "reviewed"
    check(progress().cards["italian/piano/1"].box == 1, "the review is saved")
end

function PARTS.keys()
    -- only the keyboard: the ladder's test, and a promotion
    for _ = 1, 40 do if ui.focus == "two_rooks" then break end; press(0x0f) end
    press(0x1c)
    for _ = 1, 40 do if ui.focus == "two_rooks/ladder3" then break end; press(0x0f) end
    press(0x1c)
    for i, mv in ipairs(lessons.line("two_rooks/ladder").moves) do
        if mv.mine then my_turn(); check(brd.pos.n == i - 1, "at move " .. i); move_keys(mv.m) end
    end
    wait(300); shot "test"
    check(progress().lessons["two_rooks/ladder"].best == 100, "the test is saved: 100 %")
    press(0x01); press(0x01)
    check(widget("play"), "Esc goes back to the start")
    click "king_pawn"; shot "seven"
    click "king_pawn/sixth2"
    for _, mv in ipairs(lessons.line("king_pawn/sixth").moves) do
        if mv.mine then
            my_turn(); move_keys(mv.m)
            if chess.promo(mv.m) > 0 then
                check(brd.promoting, "asks for the piece"); shot "promotion"
                press(0x4d); press(0x4b); press(0x1c)
            end
        end
    end
    wait(300)
    check(progress().lessons["king_pawn/sixth"].wrong == 0, "no mistake counted")
    click "back"; click "back"; click "dragon"; click "dragon/yugoslav2"
    my_turn(); check(brd.flip, "Black sits below"); wait(300)
    move_keys(brd.pos:parse("c5")); shot "black"
end

function PARTS.ending()
    click "queen_mate"; click "queen_mate/play"
    local n = 0
    while my_turn("again") do
        n = n + 1
        click "hint"
        local a = brd.arrows[1]
        local m
        for _, x in ipairs(brd.pos:moves()) do if chess.from(x) == a[1] and chess.to(x) == a[2] then m = x end end
        move_mouse(m)
        if n == 3 then shot "play" end
    end
    shot "mate"
    check(brd.pos:over() == "mate" and n <= 10, "mated in " .. n)
    check(progress().lessons["queen_mate/play"].practised, "saved")
    click "back"; click "back"; click "rook_endings"; shot "rooks"
end

function PARTS.game()
    click "play"; click "level1"; click "w"; click "vienna"; shot "setup"
    click "start"
    for _, san in ipairs { "e4", "Nc3", "f4" } do my_turn(); move_mouse(assert(brd.pos:parse(san), san)) end
    my_turn(); shot "opening"
    click "undo"; my_turn()
    check(brd.pos.n == 4, "one move taken back")
    -- give the queen away
    move_mouse(brd.pos:parse("Qg4")); my_turn()
    move_mouse(brd.pos:parse("Qxg7") or brd.pos:parse("Qxd7+") or brd.pos:moves()[1]); my_turn("new")
    for _ = 1, 3 do if my_turn("new") and widget("board") then move_mouse(brd.pos:moves()[1]) end end
    if my_turn("new") then click "back"; shot "leave"; click "stay"; click "resign" end
    for _ = 1, 400 do if widget("worst1") then break end; wait(100) end
    check(widget("worst1"), "a mistake was found")
    click "worst1"; shot "mistakes"
    click "keep"
    local p, own = progress(), 0
    for id in pairs(p.cards) do if id:find("^own|") then own = own + 1 end end
    check(own >= 1 and own <= 3 and #p.games == 1 and p.settings.opening == "vienna", "the game and its mistakes are saved")
    click "new"; click "back"; click "progress"; shot "progress"
    click "back"; click "reviews"; shot "own"
    check(brd, "a position of the game as a review")
end

local after = app.on_start
app.on_start = function(...)
    if after then after(...) end
    co = coroutine.create(function()
        wait(600)
        PARTS[part]()
        print("DONE")
        app.quit()
    end)
    assert(coroutine.resume(co))
end
dofile("/apps/chess-teacher/main.lua")
