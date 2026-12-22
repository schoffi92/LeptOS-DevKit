-- myapp: a game for LeptOS in Lua, made from the devkit's lua-game
-- template: catch the falling stars with the paddle. Left/Right (or A/D)
-- or a game pad (the D-pad or the left stick) move it; three missed and
-- the game is over; Space, Enter or the pad's A starts again; Esc quits.
--
-- gfx draws, reads the keys and the pads (devkit lua/lua_api.md);
-- require "game" gives the achievements (declared in achievements.json),
-- the stats and a save folder (devkit docs/porting-games.md). LeptOS
-- records the time played by itself (the manifest's "game": true).

local gfx = require "gfx"
local sys = require "sys"
local _ = sys.gettext("myapp")

-- Achievements: nil when the game is run outside its pack (it then
-- plays the same, without them).
local game
do
  local ok, g = pcall(require, "game")
  if ok and g.init() then game = g end
end

local W, H, PADDLE = 320, 240, 48
local w = assert(gfx.open(W, H, _("My App")))
w:focus()

local stars, paddle, score, missed, streak, over

local function drop(s)
  s.x = math.random(8, W - 8)
  s.y = -math.random(0, 120)
  s.speed = math.random(60, 100) + score * 2
end

local function restart()
  paddle, score, missed, streak, over = W / 2, 0, 0, 0, false
  stars = {}
  for i = 1, 4 do stars[i] = {}; drop(stars[i]) end
end

local function caught()
  score, streak = score + 1, streak + 1
  if not game then return end
  game.unlock("first_catch")
  game.progress("hundred", game.add_stat("catches"))
  if streak == 10 then game.unlock("steady") end
end

-- The game ended: the best score is a stat (max_stat keeps the larger),
-- the last one a file in the save folder.
local function game_over()
  over = true
  if not game then return end
  over = game.max_stat("best", score) and "best" or true
  game.add_stat("games")
  local f = io.open(game.save_path("last.txt"), "w")
  if f then f:write(score, "\n"); f:close() end
end

local function update(dt, move)
  if over then return end
  paddle = math.max(PADDLE / 2, math.min(W - PADDLE / 2, paddle + move * 200 * dt))
  for __, s in ipairs(stars) do
    s.y = s.y + s.speed * dt
    if s.y >= H - 20 and s.y < H - 12 and math.abs(s.x - paddle) < PADDLE / 2 + 4 then
      caught()
      drop(s)
    elseif s.y > H then
      streak, missed = 0, missed + 1
      if missed == 3 then game_over(); return end
      drop(s)
    end
  end
end

local function draw()
  w:fill(0, 0, W, H, 0x141828)
  for __, s in ipairs(stars) do w:fill(math.floor(s.x) - 4, math.floor(s.y) - 4, 8, 8, 0xFFD040) end
  w:fill(math.floor(paddle - PADDLE / 2), H - 16, PADDLE, 6, over and 0x787882 or 0x5AA0E6)
  w:text(6, 6, tostring(score), 0xE6E6F0, 2)
  for i = 1, missed do w:fill(W - 14 - (i - 1) * 10, 8, 8, 8, 0xDC3C32) end
  if over then
    local msg = over == "best" and _("A new best!") or _("Game over")
    w:text((W - w:textwidth(msg, 2)) // 2, H // 2 - 20, msg, 0xFFFFFF, 2)
    local hint = _("Space: again   Esc: quit")
    w:text((W - w:textwidth(hint, 1)) // 2, H // 2 + 6, hint, 0xA0A8B8, 1)
  end
  w:show()
end

restart()
local held = {}
local last = gfx.clock()
local next_frame = last
while true do
  local e = w:wait(math.max(1, math.floor(next_frame - gfx.clock())))
  if e.type == "close" then break end
  if e.type == "key" then
    held[e.scancode] = e.pressed or nil
    if e.pressed and e.scancode == 0x01 then break end            -- Esc
    if e.pressed and over and (e.char == " " or e.scancode == 0x1C) then restart() end
  end
  local now = gfx.clock()
  if now >= next_frame then
    local move = 0
    if held[0x4B] or held[0x1E] then move = move - 1 end           -- Left, A
    if held[0x4D] or held[0x20] then move = move + 1 end           -- Right, D
    local pads = gfx.pads()
    local p = pads[1] and gfx.pad(pads[1].id)
    if p then
      if p.lx and math.abs(p.lx) > 0.2 then move = p.lx end
      if p.left then move = -1 elseif p.right then move = 1 end
      if over and p.a then restart() end
    end
    update(math.min(0.1, (now - last) / 1000), move)
    last = now
    draw()
    next_frame = now + 1000 / 60
  end
end
w:close()
