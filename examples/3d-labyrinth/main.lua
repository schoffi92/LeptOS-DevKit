-- labyrinth: a 3D maze for LeptOS in Lua. Walk the labyrinth and find
-- the green orb; finding it ends the level, and Enter or Space starts a
-- bigger labyrinth.
--
-- The gfx module draws in 2D only (devkit lua/lua_api.md), so the 3D
-- view is a raycaster: one ray per two screen columns through a grid
-- maze, each wall drawn as a vertical strip with w:fill, nearer walls
-- taller.
--
-- Keys: W/S or Up/Down walk, A/D strafe, Left/Right or Q/E turn,
--       Shift run, M map, Esc quit. Dragging with the left button turns.
--       The keypad's 8/2/4/6 work as the arrows.
-- Pad:  left stick (D-pad up/down) walk and strafe, right stick (D-pad
--       left/right) turn, RT, LT or the left stick pressed run, Back or Y
--       map, A or Start the next labyrinth.
--
-- Achievements (declared in achievements.json) and stats come from
-- require "game" (devkit lua/lua_api.md, docs/porting-games.md). Run
-- outside its pack the game has none, and plays the same without them.

local gfx = require "gfx"
local sys = require "sys"
local _, ngettext = sys.gettext("labyrinth")

-- Achievements: nil when the game runs outside its pack (or the system
-- has no libgame); every use below first asks `if game`.
local game
do
  local ok, g = pcall(require, "game")
  if ok and g.init() then game = g end
end

local floor, sqrt, abs, sin, cos, min, max =
  math.floor, math.sqrt, math.abs, math.sin, math.cos, math.min, math.max

math.randomseed()

-- Screen ------------------------------------------------------------------

local W, H   = 640, 400
local HALF   = H // 2
local COL    = 2                -- pixels per ray: 2 = 320 rays
local NRAYS  = W // COL
local FRAME  = 1000 / 30        -- 30 frames a second

local w = assert(gfx.open(W, H, _("Labyrinth")))
w:focus()

-- Colours -----------------------------------------------------------------

local function rgb(r, g, b)
  r = floor(r); g = floor(g); b = floor(b)
  if r < 0 then r = 0 elseif r > 255 then r = 255 end
  if g < 0 then g = 0 elseif g > 255 then g = 255 end
  if b < 0 then b = 0 elseif b > 255 then b = 255 end
  return (r << 16) | (g << 8) | b
end

-- Sky and floor: horizontal bands, darker towards the horizon (far away).
local BANDS = 20
local ceil_bands, floor_bands = {}, {}
for i = 0, BANDS - 1 do
  local t = i / (BANDS - 1)                 -- 0 at the edge, 1 at the horizon
  local f = 1 - 0.85 * t
  ceil_bands[i] = rgb(30 * f + 4, 34 * f + 5, 58 * f + 8)
  floor_bands[i] = rgb(70 * f + 6, 58 * f + 5, 44 * f + 4)
end

-- The maze ----------------------------------------------------------------

local DIRS = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }

-- A perfect maze of n x n cells by depth-first carving, on a (2n+1)^2 grid
-- of tiles (1 = wall, 0 = open), with a few extra openings for loops.
local function make_maze(n)
  local G = 2 * n + 1
  local g = {}
  for y = 0, G - 1 do
    local row = {}
    for x = 0, G - 1 do row[x] = 1 end
    g[y] = row
  end
  local visited = { [0] = true }
  local stack = { { 0, 0 } }
  g[1][1] = 0
  while #stack > 0 do
    local c = stack[#stack]
    local cx, cy = c[1], c[2]
    local opts = {}
    for i = 1, 4 do
      local d = DIRS[i]
      local nx, ny = cx + d[1], cy + d[2]
      if nx >= 0 and nx < n and ny >= 0 and ny < n and not visited[ny * n + nx] then
        opts[#opts + 1] = { nx, ny, d }
      end
    end
    if #opts == 0 then
      stack[#stack] = nil
    else
      local o = opts[math.random(#opts)]
      local nx, ny, d = o[1], o[2], o[3]
      g[2 * cy + 1 + d[2]][2 * cx + 1 + d[1]] = 0
      g[2 * ny + 1][2 * nx + 1] = 0
      visited[ny * n + nx] = true
      stack[#stack + 1] = { nx, ny }
    end
  end
  -- Knock out a few inner walls so there is more than one way round.
  for i = 1, n do
    local x, y = math.random(1, G - 2), math.random(1, G - 2)
    if (x % 2 == 1 and y % 2 == 0) or (x % 2 == 0 and y % 2 == 1) then
      g[y][x] = 0
    end
  end
  return g, G
end

-- How many tiles each open tile is from (sx, sy), walking: a breadth-first
-- search. Returns { [y * G + x] = steps }, and the cell farthest away.
local function distances(g, G, sx, sy)
  local dist = { [sy * G + sx] = 0 }
  local queue, head = { { sx, sy } }, 1
  local best, bx, by = 0, sx, sy
  while head <= #queue do
    local c = queue[head]; head = head + 1
    local x, y = c[1], c[2]
    local d = dist[y * G + x]
    if d > best and x % 2 == 1 and y % 2 == 1 then best, bx, by = d, x, y end
    for i = 1, 4 do
      local nx, ny = x + DIRS[i][1], y + DIRS[i][2]
      if g[ny][nx] == 0 and not dist[ny * G + nx] then
        dist[ny * G + nx] = d + 1
        queue[#queue + 1] = { nx, ny }
      end
    end
  end
  return dist, bx, by
end

-- Game state --------------------------------------------------------------

local grid, G                 -- the maze
local seen                    -- tiles the player has seen, for the map
local px, py                  -- the player's position (tiles)
local dirx, diry              -- looking direction
local planex, planey          -- the camera plane (field of view)
local orbx, orby              -- the green orb
local orb_seen
local glow                    -- tile -> how strongly the orb lights it
local level = 1
local state                   -- "play" or "won"
local start_time, end_time
local walked                  -- how far the player walked (tiles: metres)
local show_map = true
local zbuf = {}               -- each column's wall distance, to hide the orb

-- What this level's achievements ask about, kept as it is played and
-- handed to the game module once, when the orb is found.
local shortest                -- the shortest way from the start to the orb, tiles
local map_used                -- the player walked with the map on
local kbd_used, pad_used      -- played with the keyboard or mouse, with a pad
local spun = 0                -- turned (radians, + right) since the last step
local new_best                -- this win set a best time

-- Mazes grow by two cells a side each level up to this size (level 10):
-- the map then still fits in its corner, and a new maze is made at once.
local MAX_CELLS = 25

local function new_game()
  local n = min(5 + 2 * level, MAX_CELLS)   -- level 1: 7 x 7 cells
  grid, G = make_maze(n)
  seen = {}
  px, py = 1.5, 1.5
  -- Face the open corridor next to the start.
  if grid[1][2] == 0 then dirx, diry = 1, 0 else dirx, diry = 0, 1 end
  planex, planey = -diry * 0.66, dirx * 0.66
  local ox, oy = select(2, distances(grid, G, 1, 1))   -- not `local _, ...`: _ is gettext
  orbx, orby = ox + 0.5, oy + 0.5
  -- The orb's light goes along the passages, not through walls: it
  -- fades with the walk from the orb, so a green glow means it is near.
  glow = {}
  local from_orb = distances(grid, G, ox, oy)
  for k, d in pairs(from_orb) do
    glow[k] = 1 / (1 + d * d * 0.12)
  end
  shortest = from_orb[1 * G + 1]
  map_used, kbd_used, pad_used, new_best = false, false, false, false
  spun = 0
  orb_seen = false
  state = "play"
  start_time = gfx.clock()
  end_time = nil
  walked = 0
end

-- Achievements ------------------------------------------------------------
--
-- Calls to the game module write the player's record to disk, so they are
-- made when something happens (an orb found), not every frame: the metres
-- walked are added up here and handed over every few seconds.

local metres_due = 0          -- walked, not yet added to the "metres" stat
local dizzy_done = false      -- "dizzy" was asked for in this run

local function flush_metres()
  local n = floor(metres_due)
  if not game or n < 1 then return end
  metres_due = metres_due - n
  game.progress("marathon", game.add_stat("metres", n))
end

local function level_won(ms)
  flush_metres()
  if not game then return end
  game.unlock("first_orb")
  game.progress("collector", game.add_stat("orbs"))   -- add_stat: by 1
  game.max_stat("level", level)                       -- the highest level done
  if level >= 5 then game.unlock("level5") end
  if level >= 10 then game.unlock("level10") end
  if not map_used then game.unlock("by_heart") end
  if level >= 2 and ms < 30000 then game.unlock("quick") end
  -- `shortest` counts tiles centre to centre; cutting the corners walks
  -- about a tenth less, so this leaves room to dither, not a wrong turn.
  if walked <= shortest then game.unlock("straight") end
  if pad_used and not kbd_used then game.unlock("couch") end
  -- min_stat keeps the smaller: true when this is the best time yet.
  if level == 1 then new_best = game.min_stat("level1_ms", floor(ms)) end
end

local function blocked(x, y)
  local row = grid[floor(y)]
  return not row or row[floor(x)] ~= 0
end

local RADIUS = 0.22

-- Move by (dx, dy), one axis at a time, so the player slides along a wall
-- instead of sticking to it. A move into a wall stops RADIUS short of it.
local function try_move(dx, dy)
  if dx ~= 0 then
    local nx = px + dx
    local ex = nx + (dx > 0 and RADIUS or -RADIUS)     -- the leading edge
    if not blocked(ex, py - RADIUS) and not blocked(ex, py + RADIUS) then
      px = nx
    elseif dx > 0 then
      px = max(px, floor(ex) - RADIUS - 1e-6)          -- up to the wall's west face
    else
      px = min(px, floor(ex) + 1 + RADIUS + 1e-6)      -- up to its east face
    end
  end
  if dy ~= 0 then
    local ny = py + dy
    local ey = ny + (dy > 0 and RADIUS or -RADIUS)
    if not blocked(px - RADIUS, ey) and not blocked(px + RADIUS, ey) then
      py = ny
    elseif dy > 0 then
      py = max(py, floor(ey) - RADIUS - 1e-6)
    else
      py = min(py, floor(ey) + 1 + RADIUS + 1e-6)
    end
  end
end

local function turn(a)
  spun = spun + a
  local c, s = cos(a), sin(a)
  dirx, diry = dirx * c - diry * s, dirx * s + diry * c
  planex, planey = planex * c - planey * s, planex * s + planey * c
end

-- Input -------------------------------------------------------------------

-- Keys by scancode (PC set 1). The arrows come with `extended`, and share
-- their scancodes with the keypad's 8/2/4/6, so a key is named by its
-- scancode plus 0x100 when extended. That also keeps out the "fake Shift"
-- (an extended 0x2A) some keyboards send around the arrows: it is not a
-- real Shift, so it does not make the player run.
local function keycode(e)
  return e.extended and (e.scancode | 0x100) or e.scancode
end

local held = {}               -- keycode -> true while the key is down
local SC = {
  esc = 0x01, w = 0x11, a = 0x1E, s = 0x1F, d = 0x20, q = 0x10, e = 0x12,
  m = 0x32, enter = 0x1C, kpenter = 0x11C, space = 0x39,
  lshift = 0x2A, rshift = 0x36,
  up = 0x148, down = 0x150, left = 0x14B, right = 0x14D,
  kp8 = 0x48, kp2 = 0x50, kp4 = 0x4B, kp6 = 0x4D,
}

local function down(...)
  for i = 1, select("#", ...) do
    if held[select(i, ...)] then return true end
  end
  return false
end

-- Game pads (gfx 1.8, devkit docs/gamepads.md). Pads are asked, not sent
-- as events: the game reads the first one once a frame. One can be
-- plugged in or pulled out at any time, so it is looked for again every
-- frame, and gfx.pad gives nil for one that has just gone.

local DEAD = 0.15             -- a stick nearer the middle counts as let go
local focused = true          -- the pad drives the game only while it has focus
local pad_id, pad_rumble      -- the pad in use, and whether it can rumble
local pad                     -- its state this frame, or nil: no pad
local pad_was = {}            -- its buttons last frame, to act once a press

-- A stick's axis without its dead zone, the rest stretched to -1 .. 1, so
-- a slight push walks slowly and a full one at full speed.
local function stick(v)
  if not v or abs(v) < DEAD then return 0 end
  return (v - (v > 0 and DEAD or -DEAD)) / (1 - DEAD)
end

local function read_pad()
  local p = gfx.pads()[1]
  pad = p and focused and gfx.pad(p.id) or nil
  pad_id, pad_rumble = p and p.id, p and p.rumble
  if pad and not p.standard then
    -- A pad without the standard layout: its hat is the D-pad (gfx.pad
    -- gives up/down/left/right for any pad), its first button A, its
    -- first two axes the left stick.
    pad.a, pad.lx, pad.ly = pad.buttons[1], pad.axes[1], pad.axes[2]
  end
end

-- Whether a pad button went down this frame, not only is held.
local function pad_pressed(name)
  return pad and pad[name] and not pad_was[name]
end

local function update(dt)
  if state ~= "play" then return end
  local run = down(SC.lshift, SC.rshift)
  local spin, fx, fy = 0, 0, 0          -- turning, forward, to the right
  if down(SC.left, SC.kp4, SC.q) then spin = spin - 1 end
  if down(SC.right, SC.kp6, SC.e) then spin = spin + 1 end
  if down(SC.up, SC.kp8, SC.w) then fx = fx + 1 end
  if down(SC.down, SC.kp2, SC.s) then fx = fx - 1 end
  if down(SC.d) then fy = fy + 1 end
  if down(SC.a) then fy = fy - 1 end
  if pad then
    if pad.up or pad.down or pad.left or pad.right or stick(pad.lx) ~= 0
        or stick(pad.ly) ~= 0 or stick(pad.rx) ~= 0 then
      pad_used = true
    end
    if pad.up then fx = fx + 1 end
    if pad.down then fx = fx - 1 end
    if pad.left then spin = spin - 1 end
    if pad.right then spin = spin + 1 end
    fx = fx - stick(pad.ly)             -- stick up is -, forward
    fy = fy + stick(pad.lx)
    spin = spin + stick(pad.rx)
    if (pad.rt or 0) > 0.5 or (pad.lt or 0) > 0.5 or pad.ls then run = true end
  end
  spin = max(-1, min(1, spin))
  if spin ~= 0 then turn(spin * 2.4 * dt) end
  local len = sqrt(fx * fx + fy * fy)
  if len > 0 then
    -- Never faster than full speed, keys and stick together or diagonally.
    if len > 1 then fx, fy = fx / len, fy / len end
    local speed = (run and 4.2 or 2.5) * dt
    -- Strafing goes along the camera plane (to the right of the view).
    local rx, ry = -diry, dirx
    local ox, oy = px, py
    try_move((dirx * fx + rx * fy) * speed, (diry * fx + ry * fy) * speed)
    local step = sqrt((px - ox) ^ 2 + (py - oy) ^ 2)
    walked, metres_due = walked + step, metres_due + step
    if step > 0 then
      spun = 0
      if show_map then map_used = true end
    end
  end
  -- Ten whole turns one way without a step: a hidden achievement.
  if game and not dizzy_done and abs(spun) >= 10 * 2 * math.pi then
    dizzy_done = true
    game.unlock("dizzy")
  end
  local dx, dy = orbx - px, orby - py
  if dx * dx + dy * dy < 0.45 * 0.45 then
    state = "won"
    end_time = gfx.clock()
    if pad and pad_rumble then gfx.rumble(pad_id, 0.4, 0.8, 250) end
    level_won(end_time - start_time)
  end
end

-- Drawing -----------------------------------------------------------------

-- A wall's colour; `lit` is the orb's light on it, 0 to 1.
local function wall_colour(side, mx, my, row, brick, perp, lit)
  -- Stone, a little different brick to brick.
  local h = (mx * 73 + my * 151 + row * 31 + brick * 17) % 7
  local tint = 0.88 + h * 0.03
  local r, g, b = 120 * tint, 112 * tint, 104 * tint
  if side == 1 then r, g, b = r * 0.72, g * 0.72, b * 0.72 end
  local f = 1 / (1 + perp * perp * 0.045)
  if f < 0.1 then f = 0.1 end
  -- The orb's light tints the stone green, so the bricks still show.
  local k = 1 - 0.35 * lit
  return rgb(r * f * k, g * f * (1 + 0.8 * lit) + 20 * lit, b * f * k)
end

local ROWS = 4                -- brick rows a wall is tall

local function draw_walls()
  for i = 0, NRAYS - 1 do
    local camx = 2 * (i + 0.5) / NRAYS - 1
    local rdx, rdy = dirx + planex * camx, diry + planey * camx
    local mapx, mapy = floor(px), floor(py)
    local ddx = rdx == 0 and 1e30 or abs(1 / rdx)
    local ddy = rdy == 0 and 1e30 or abs(1 / rdy)
    local stepx, stepy, sidex, sidey
    if rdx < 0 then stepx = -1; sidex = (px - mapx) * ddx
    else stepx = 1; sidex = (mapx + 1 - px) * ddx end
    if rdy < 0 then stepy = -1; sidey = (py - mapy) * ddy
    else stepy = 1; sidey = (mapy + 1 - py) * ddy end
    local side = 0
    seen[mapy * G + mapx] = true
    while true do
      if sidex < sidey then
        sidex = sidex + ddx; mapx = mapx + stepx; side = 0
      else
        sidey = sidey + ddy; mapy = mapy + stepy; side = 1
      end
      seen[mapy * G + mapx] = true
      if grid[mapy][mapx] ~= 0 then break end
    end
    local perp = side == 0 and (sidex - ddx) or (sidey - ddy)
    if perp < 0.0001 then perp = 0.0001 end
    zbuf[i] = perp

    local wallx = side == 0 and py + perp * rdy or px + perp * rdx
    wallx = wallx - floor(wallx)      -- where along the wall the ray hit
    -- The orb's light on this face: that of the open tile in front of it.
    local fx, fy = mapx, mapy
    if side == 0 then fx = fx - stepx else fy = fy - stepy end
    local lit = glow[fy * G + fx] or 0

    local lineh = H / perp
    local top = HALF - lineh / 2
    local x = i * COL
    local y0 = max(0, floor(top))
    local y1 = min(H, floor(top + lineh))
    if y1 <= y0 then
      -- too far away to cover a pixel
    elseif lineh < 18 then
      w:fill(x, y0, COL, y1 - y0, wall_colour(side, mapx, mapy, 0, 0, perp, lit))
    else
      -- Mortar behind, bricks in front of it.
      local f = 1 / (1 + perp * perp * 0.045)
      w:fill(x, y0, COL, y1 - y0, rgb(40 * f, 38 * f, 36 * f))
      local rowh = lineh / ROWS
      local gap = max(1, rowh * 0.08)
      for row = 0, ROWS - 1 do
        local u = wallx * 2 + (row % 2 == 0 and 0 or 0.5)
        local brick = floor(u)
        local frac = u - brick
        local joint = 0.035 * min(4, perp + 1)
        if frac > joint and frac < 1 - joint then
          local ya = max(0, floor(top + row * rowh + gap))
          local yb = min(H, floor(top + (row + 1) * rowh))
          if yb > ya then
            w:fill(x, ya, COL, yb - ya, wall_colour(side, mapx, mapy, row, brick, perp, lit))
          end
        end
      end
    end
  end
end

-- The orb: a sphere drawn column by column, each column only where no
-- wall stands nearer, in rings from dark edge to bright core.
local function draw_orb(t)
  local sx, sy = orbx - px, orby - py
  local inv = 1 / (planex * diry - dirx * planey)
  local tx = inv * (diry * sx - dirx * sy)
  local depth = inv * (-planey * sx + planex * sy)
  if depth < 0.15 then return end
  local cx = (W / 2) * (1 + tx / depth)
  local r = (H * 0.17 / depth) * (1 + 0.06 * sin(t * 4))
  local cy = HALF + (0.12 + 0.06 * sin(t * 2.3)) * H / depth
  if cx + r < 0 or cx - r >= W then return end
  local f = 1 / (1 + depth * depth * 0.02)
  local rings = {
    { 1.00, 0, 0, rgb(10 * f, 110 * f, 30 * f) },
    { 0.80, -0.08, -0.08, rgb(30 * f, 170 * f, 50 * f) },
    { 0.55, -0.16, -0.16, rgb(70 * f, 225 * f, 90 * f) },
    { 0.28, -0.26, -0.26, rgb(190 * f, 255 * f, 200 * f) },
  }
  local first = max(0, floor((cx - r) / COL))
  local last = min(NRAYS - 1, floor((cx + r) / COL))
  local drawn = false
  for i = first, last do
    if depth < zbuf[i] then
      drawn = true
      local x = i * COL
      local mid = x + COL / 2
      for k = 1, #rings do
        local rg = rings[k]
        local rr = r * rg[1]
        local ccx, ccy = cx + rg[2] * r, cy + rg[3] * r
        local dx = mid - ccx
        if abs(dx) < rr then
          local hh = sqrt(rr * rr - dx * dx)
          local ya = max(0, floor(ccy - hh))
          local yb = min(H, floor(ccy + hh))
          if yb > ya then w:fill(x, ya, COL, yb - ya, rg[4]) end
        end
      end
    end
  end
  if drawn then orb_seen = true end
end

local function draw_map()
  local cell = max(2, min(6, 150 // G))
  local size = cell * G
  local ox, oy = 8, 8
  w:fill(ox - 2, oy - 2, size + 4, size + 4, 0x10141C)
  for y = 0, G - 1 do
    local row = grid[y]
    for x = 0, G - 1 do
      if seen[y * G + x] then
        local c = row[x] ~= 0 and 0x8A8378 or 0x2C3140
        w:fill(ox + x * cell, oy + y * cell, cell, cell, c)
      end
    end
  end
  if orb_seen then
    w:fill(ox + floor((orbx - 0.5) * cell), oy + floor((orby - 0.5) * cell), cell, cell, 0x30FF60)
  end
  local mx, my = ox + floor(px * cell), oy + floor(py * cell)
  w:fill(mx - 1, my - 1, 3, 3, 0xFFD060)
  w:fill(floor(mx + dirx * cell * 1.5), floor(my + diry * cell * 1.5), 1, 1, 0xFFD060)
end

local function clock_text(ms)
  local s = floor(ms / 1000)
  return string.format("%d:%02d", s // 60, s % 60)
end

local function centred(y, s, colour, scale)
  w:text((W - w:textwidth(s, scale)) // 2, y, s, colour, scale)
end

local function draw()
  local t = gfx.clock() / 1000
  -- Sky and floor.
  local bh = HALF / BANDS
  for i = 0, BANDS - 1 do
    local ya = floor(i * bh)
    local yb = floor((i + 1) * bh)
    w:fill(0, ya, W, yb - ya, ceil_bands[i])
    w:fill(0, H - yb, W, yb - ya, floor_bands[i])
  end
  draw_walls()
  draw_orb(t)
  if show_map then draw_map() end

  -- What the player needs to know.
  local now = (end_time or gfx.clock()) - start_time
  local hud = string.format(_("Level %d   %s"), level, clock_text(now))
  w:text(W - w:textwidth(hud, 2) - 10, 10, hud, 0xFFD060, 2)

  if state == "play" then
    if now < 6000 then
      centred(H - 64, _("Find the green orb!"), 0x60FF80, 2)
    end
    if pad then
      centred(H - 18, _("Left stick walk  Right stick turn  RT run  Back map"), 0xB0B8C8, 1)
    else
      centred(H - 18, _("W/S walk  A/D strafe  Q/E turn  Shift run  M map  Esc quit"), 0xB0B8C8, 1)
    end
  else
    local bw, bh2 = 440, 150
    local bx, by = (W - bw) // 2, (H - bh2) // 2
    w:fill(bx - 3, by - 3, bw + 6, bh2 + 6, 0x30FF60)
    w:fill(bx, by, bw, bh2, 0x0C1A10)
    centred(by + 16, _("You found the green orb!"), 0x60FF80, 2)
    centred(by + 50, string.format(_("Time: %s"), clock_text(now)), 0xFFFFFF, 2)
    local metres = floor(walked + 0.5)
    centred(by + 76, ngettext("Walked %d metre", "Walked %d metres", metres):format(metres), 0xFFFFFF, 2)
    if new_best then centred(by + 98, _("New best time!"), 0xFFD060, 1) end
    centred(by + 116, pad and _("A: next labyrinth") or _("Enter or Space: next labyrinth   Esc: quit"), 0xB0D8B8, 1)
  end
  w:show()
end

-- Main loop ---------------------------------------------------------------

local function next_level()
  level = level + 1
  new_game()
end

new_game()
local running = true
local last = gfx.clock()
local next_frame = last
local drag_x
local flushed = last          -- when the metres walked were last handed over

while running do
  local e = w:wait(max(1, floor(next_frame - gfx.clock())))
  if e.type == "close" then
    running = false
  elseif e.type == "key" then
    local k = keycode(e)
    held[k] = e.pressed or nil
    if e.pressed then
      if state == "play" and k ~= SC.esc then kbd_used = true end
      if k == SC.esc then
        running = false
      elseif k == SC.m then
        show_map = not show_map
      elseif state == "won" and (k == SC.enter or k == SC.kpenter or k == SC.space) then
        next_level()
      end
    end
  elseif e.type == "focus" then
    focused = e.focused
    if not focused then held = {} end   -- keys let go elsewhere never come back up
  elseif e.type == "mouse" then
    if e.kind == "press" and e.left then
      w:focus()
      drag_x = e.x
    elseif e.kind == "move" and e.left and drag_x then
      if state == "play" then turn((e.x - drag_x) * 0.006); kbd_used = true end
      drag_x = e.x
    elseif e.kind == "release" then
      drag_x = nil
    end
  end

  local now = gfx.clock()
  if running and now >= next_frame then
    local dt = min(0.1, (now - last) / 1000)
    last = now
    read_pad()
    if pad_pressed("back") or pad_pressed("y") then show_map = not show_map end
    if state == "won" and (pad_pressed("a") or pad_pressed("start")) then next_level() end
    pad_was = pad or {}
    update(dt)
    if now - flushed > 10000 then flush_metres(); flushed = now end
    draw()
    next_frame = next_frame + FRAME
    if next_frame < now then next_frame = now + FRAME end
  end
end
flush_metres()
w:close()
