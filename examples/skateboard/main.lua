-- skateboard: a one-level skateboard game for LeptOS in Lua.
--
-- Ride the park from the start to the finish flag before the clock runs
-- out. Ollie over cones, grind the rails, fly the gaps and land tricks
-- for points. Tricks done in one go make a combo: its points are
-- multiplied by the number of tricks in it, and kept only when the
-- skater lands clean. A bad landing is a bail: the combo is lost and the
-- ride goes on from the last checkpoint.
--
-- The view is a side-scroller drawn with gfx's 2D calls (devkit
-- lua/lua_api.md): the ground is a height field sampled every 4 pixels,
-- drawn as one strip a column; the skater is a jointed figure turned by
-- its angle, drawn as thick lines of small squares.
--
-- Keys: Right push, Left brake, Space / Up ollie, Z kickflip, X shove-it,
--       C grab (hold), Left / Right in the air: flip, R restart, P pause,
--       Esc quit.
-- A game pad (gfx 1.8) works alongside: the stick or D-pad as Left and
-- Right, A ollie, X kickflip, B shove-it, Y or a trigger grab, Start
-- pause, Back restart.
--
-- Achievements and stats (require "game", libgame; devkit
-- docs/porting-games.md): declared in achievements.json, unlocked where
-- the moment happens (a combo landed, the finish), and only in real play.
-- Run outside its pack (lua main.lua), the game plays the same without.

local gfx = require "gfx"
local sys = require "sys"
local _ = sys.gettext("skateboard")

-- The game module: nil when it is missing or game.init fails (no pack).
local game
do
  local ok, g = pcall(require, "game")
  if ok and g.init() then game = g end
end

-- Unlock an achievement. Called once at the moment, never every frame;
-- a second unlock of the same one does nothing (it returns false).
local function achieve(id)
  if game then game.unlock(id) end
end

local floor, ceil, sqrt, abs, sin, cos, atan, min, max, pi =
  math.floor, math.ceil, math.sqrt, math.abs, math.sin, math.cos, math.atan,
  math.min, math.max, math.pi
local TAU = 2 * pi

-- Screen ------------------------------------------------------------------

local W, H  = 640, 400
local BASE  = 280             -- the screen row of the camera's height
local FRAME = 1000 / 30       -- 30 frames a second

local w = assert(gfx.open(W, H, _("Skateboard")))
w:focus()

-- Tuning ------------------------------------------------------------------

local G          = 980        -- gravity, pixels/s²
local OLLIE      = 390        -- an ollie's upward speed
local PUSH       = 300        -- pushing speeds up this much a second...
local PUSH_MAX   = 360        -- ...up to this speed
local BRAKE      = 420
local ROLL       = 14         -- rolling friction
local DRAG       = 0.00016    -- air drag, times speed²
local VMAX       = 720
local VFALL      = 900        -- the fastest fall
local ROT        = 7.5        -- turning in the air, radians/s
local FLIP_T     = 0.42       -- a kickflip or shove-it takes this long
local LAND_TOL   = 0.75       -- land within this angle of the ground
local TIME_LIMIT = 90         -- seconds for the run
local AMATEUR    = 8000       -- the score for each rating
local PRO        = 20000

-- Helpers -----------------------------------------------------------------

local function rgb(r, g, b)
  r = floor(r); g = floor(g); b = floor(b)
  if r < 0 then r = 0 elseif r > 255 then r = 255 end
  if g < 0 then g = 0 elseif g > 255 then g = 255 end
  if b < 0 then b = 0 elseif b > 255 then b = 255 end
  return (r << 16) | (g << 8) | b
end

local function clamp(v, a, b)
  if v < a then return a elseif v > b then return b end
  return v
end

local function wrap(a)        -- an angle into -pi..pi
  return (a + pi) % TAU - pi
end

local function sign(v)
  return v > 0 and 1 or (v < 0 and -1 or 0)
end

-- The level ---------------------------------------------------------------
--
-- A height field: hf[i] is the ground's height (y up) at x = i * STEP.
-- kind[i] says what the stretch from sample i-1 to i is made of. The
-- builder below lays the park out left to right from a cursor (cx, cy).
-- A piece covers whole samples: its length is rounded down to a multiple
-- of STEP (a 46-pixel flat is 44 pixels), so give lengths that are
-- multiples of 4 where something else has to line up with them.

local STEP = 4
local CONCRETE, WOOD, PIT = 0, 1, 2
local hf, kind, pitrim = { [0] = 0 }, { [0] = CONCRETE }, {}
local coins, cones, rails, checkpoints = {}, {}, {}, {}
local cx, cy = 0, 0
local finish_x

local function seg(len, fn, k)
  local n = max(1, len // STEP)
  local i0, y0 = cx // STEP, cy
  for j = 1, n do
    hf[i0 + j] = y0 + fn(j / n)
    kind[i0 + j] = k or CONCRETE
  end
  cx = cx + n * STEP
  cy = y0 + fn(1)
end

local function flat(len, k) seg(len, function() return 0 end, k) end
local function slope(len, dh, k) seg(len, function(t) return dh * t end, k) end
local function smooth(len, dh) seg(len, function(t) return dh * (1 - cos(pi * t)) / 2 end) end
local function kicker(len, h) seg(len, function(t) return h * t * t end, WOOD) end
local function dip(len, depth) seg(len, function(t) return -depth * (1 - cos(TAU * t)) / 2 end) end
local function drop(dh) cy = cy - dh end
local function rise(dh) cy = cy + dh end
local function stairs(n, run, dh)
  for _k = 1, n do flat(run); drop(dh) end
end
local function pit(len)
  local rim, i0 = cy, cx // STEP
  seg(len, function() return -1000 end, PIT)
  for i = i0 + 1, cx // STEP do pitrim[i] = rim end
  cy = rim
end

-- Things placed relative to the cursor, before the ground under them.
local function coin_line(off, n, gap, h)
  for i = 0, n - 1 do coins[#coins + 1] = { x = cx + off + i * gap, y = cy + h } end
end
local function coin_arc(off, n, len, h, peak)
  for i = 0, n - 1 do
    local t = i / (n - 1)
    coins[#coins + 1] = { x = cx + off + t * len, y = cy + h + peak * sin(pi * t) }
  end
end
local function cone(off) cones[#cones + 1] = { x = cx + off } end
local function rail(off, len, h, dh)
  rails[#rails + 1] = { x1 = cx + off, y1 = cy + h, x2 = cx + off + len, y2 = cy + h + dh }
end
local function checkpoint(off) checkpoints[#checkpoints + 1] = cx + off end

-- The park.
checkpoint(60)
flat(640)
coin_line(40, 5, 50, 26)
flat(360)
-- a first kicker
coin_arc(60, 5, 220, 44, 70)
kicker(110, 34); drop(34)
flat(420)
-- cones to ollie
cone(140); coin_arc(80, 3, 120, 36, 46)
cone(380); coin_arc(320, 3, 120, 36, 46)
flat(560)
-- a flat rail
rail(80, 320, 34, 0); coin_line(110, 5, 64, 62)
flat(560)
-- downhill
checkpoint(20)
smooth(520, -120)
flat(220)
-- a funbox with a rail on top
slope(150, 52, WOOD)
rail(40, 200, 24, 0)
flat(280, WOOD)
slope(150, -52, WOOD)
flat(320)
-- stairs with a handrail: it falls 20 every 44, as the stairs do, and
-- passes 20 pixels over each step's edge
checkpoint(40)
flat(240)
rail(0, 6 * 44, 40, -6 * 20)
stairs(6, 44, 20)
flat(420)
-- a bowl
coin_line(260, 3, 60, -104)
dip(640, 130)
flat(320)
-- the gap, with a run down to it
checkpoint(60)
flat(200)
smooth(300, -60)
flat(120)
kicker(120, 30)
coin_arc(0, 6, 220, 30, 90)
pit(150)
slope(200, -30, WOOD)
flat(360)
-- a long rail down a slope, and cones after it
rail(60, 520, 36, -42)
slope(640, -42)
cone(120); cone(330)
flat(460)
-- a curb to ollie up
flat(160)
rise(18)
flat(400)
-- the big air
checkpoint(40)
flat(200)
smooth(560, -170)
flat(160)
kicker(190, 90)
coin_arc(20, 7, 300, 40, 150)
pit(190)
slope(320, -90, WOOD)
flat(260)
finish_x = cx + 200
flat(900)

local NMAX = cx // STEP
local LEN = cx

local function ground(x)
  local f = x / STEP
  local i = floor(f)
  if i < 0 then return hf[0] end
  if i >= NMAX then return hf[NMAX] end
  local a = hf[i]
  return a + (hf[i + 1] - a) * (f - i)
end

-- The slope of the stretch of ground under x.
local function seg_slope(x)
  local i = clamp(floor(x / STEP), 0, NMAX - 1)
  return (hf[i + 1] - hf[i]) / STEP
end

local function kind_at(x)
  return kind[clamp(floor(x / STEP), 0, NMAX - 1) + 1]
end

local function rail_y(r, x)
  return r.y1 + (r.y2 - r.y1) * (x - r.x1) / (r.x2 - r.x1)
end

-- Game state --------------------------------------------------------------

local P = {}                  -- the skater
local state                   -- "intro", "play", "finish" or "timeup"
local intro_t, time_left, score, best_combo, coins_got, bails
local end_t                   -- seconds since the run ended
local cp_x                    -- the last checkpoint passed
local combo                   -- the tricks of the jump going on
local popups, particles
local camx, camy, safe_y
local paused = false
local anim_t = 0              -- seconds, for things that bob and spin
local finish_bonus
local cones_down              -- cones knocked over in this run
local new_best_score, new_best_time   -- for the results panel

local held = {}
local SC = {
  esc = 0x01, enter = 0x1C, space = 0x39, p = 0x19, r = 0x13,
  z = 0x2C, x = 0x2D, c = 0x2E, w = 0x11, a = 0x1E, d = 0x20,
  up = 0x48, left = 0x4B, right = 0x4D,
}
local pressed = {}            -- presses not yet acted on, by scancode

local function down(...)
  for i = 1, select("#", ...) do
    if held[select(i, ...)] then return true end
  end
  return false
end

-- A game pad (gfx 1.8, devkit docs/gamepads.md): read once a frame, in
-- read_pad below. pad.left, pad.right and pad.grab are held now; pad.id
-- is the pad's, for rumble, or nil with none plugged in.
local pad = {}

-- What the player holds, on the keys or the pad.
local function left_held() return down(SC.left, SC.a) or pad.left end
local function right_held() return down(SC.right, SC.d) or pad.right end
local function grab_held() return down(SC.c) or pad.grab end

-- A short shake of the pad, if it has motors.
local function rumble(strong, weak, ms)
  if pad.id and pad.rumble then gfx.rumble(pad.id, strong, weak, ms) end
end

local function popup(text, x, y, colour, scale)
  for _k, p in ipairs(popups) do   -- above the ones still near, not over them
    if p.t < 0.6 and abs(p.x - x) < 140 and abs(p.y - y) < 24 then y = p.y + 24 end
  end
  popups[#popups + 1] = { text = text, x = x, y = y, t = 0, colour = colour or 0xFFFFFF, scale = scale or 1 }
end

local function burst(x, y, n, colour, speed)
  for _k = 1, n do
    local a = math.random() * pi
    local v = speed * (0.4 + math.random() * 0.6)
    particles[#particles + 1] = {
      x = x, y = y, vx = cos(a) * v, vy = sin(a) * v * 0.7,
      life = 0.35 + math.random() * 0.35, colour = colour,
    }
  end
end

local function reset_player(x)
  P.x, P.y = x, ground(x)
  P.vx, P.vy = 0, 0
  P.mode = "ground"           -- "ground", "air", "grind" or "bail"
  P.ang = atan(seg_slope(x))
  P.rot = 0                   -- turned in the air by the player
  P.flip, P.fliptype = 0, nil
  P.grab, P.grabt, P.grabbed = false, 0, false
  P.rail, P.grindt = nil, 0
  P.offrail = nil             -- the rail just left, not landed on again at once
  P.airt = 0
  P.squash = 0                -- knees bent after a landing, 1 to 0
  P.pushph = 0
  P.bailt = 0
  safe_y = P.y
end

-- The camera straight onto the skater, at the start and after a bail.
local function snap_camera()
  camx, camy = clamp(P.x - 220, 0, LEN - W), P.y + 40
end

-- The tricks of the jump going on: their names, points, and kinds
-- ("grind", "flip") for the achievements.
local function new_combo()
  return { names = {}, base = 0, kinds = {} }
end

local function new_game()
  score, best_combo, coins_got, bails = 0, 0, 0, 0
  time_left = TIME_LIMIT
  combo = new_combo()
  popups, particles = {}, {}
  for _k, c in ipairs(coins) do c.taken = false end
  for _k, c in ipairs(cones) do c.hit, c.knocked = false, false end
  cones_down = 0
  new_best_score, new_best_time = false, false
  cp_x = checkpoints[1]
  reset_player(cp_x)
  snap_camera()
  state, intro_t, end_t = "intro", 2.6, 0
  finish_bonus = 0
end

-- The run is over: at the finish or when the time is up. A combo still
-- going (in the air, on a rail) does not count, and from now on nothing
-- scores, so the results panel stays as it first appears.
local function end_run(how)
  state, end_t = how, 0
  combo = new_combo()
  if not game then return end
  -- Stats: max_stat keeps the best score, min_stat the best time (in
  -- hundredths of a second); each says true for a new best.
  new_best_score = score > 0 and game.max_stat("best_score", score)
  if how == "finish" then
    local t = TIME_LIMIT - time_left
    game.add_stat("finishes")
    new_best_time = game.min_stat("best_time", floor(t * 100))
    achieve("finish")
    if bails == 0 then achieve("clean") end
    if t <= 40 then achieve("speed") end
    if score >= AMATEUR then achieve("amateur") end
    if score >= PRO then achieve("pro") end
  end
end

-- Tricks and combos -------------------------------------------------------

local function add_trick(name, points, kind)
  if state ~= "play" then return end
  combo.names[#combo.names + 1] = name
  combo.base = combo.base + points
  if kind then combo.kinds[kind] = true end
end

local function bank()
  local n = #combo.names
  if n > 0 then
    local total = combo.base * min(n, 10)
    score = score + total
    if total > best_combo then best_combo = total end
    popup(string.format("+%d", total), P.x, P.y + 80, 0xFFE060, 2)
    if total >= 1000 then rumble(0, 0.5, 150) end
    -- A combo counts once it is landed.
    if combo.kinds.grind then achieve("grind") end
    if combo.kinds.flip then achieve("flip") end
    if total >= 2000 then achieve("big_combo") end
    if game then game.progress("tricks100", game.add_stat("tricks", n)) end
  end
  combo = new_combo()
end

-- A grab held at least 0.15 s scores, once a jump.
local function finish_grab()
  if P.grab and P.grabt > 0.15 and not P.grabbed then
    add_trick(_("Grab"), 100 + floor(P.grabt * 300))
    P.grabbed = true
  end
  P.grab, P.grabt = false, 0
end

local function end_grind()
  if P.rail then
    add_trick(_("50-50 Grind"), 100 + floor(P.grindt * 300), "grind")
  end
  P.offrail = P.rail
  P.rail, P.grindt = nil, 0
end

local function bail(why)
  if #combo.names > 0 then popup(_("Combo lost"), P.x, P.y + 92, 0xFF8070) end
  combo = new_combo()
  popup(why, P.x, P.y + 80, 0xFF6050, 2)
  if state == "play" then bails = bails + 1 end
  rumble(0.7, 0.4, 300)
  P.mode, P.bailt = "bail", 0
  P.rail, P.grab, P.flip = nil, false, 0
  -- The skater tumbles one way, the board flies off another.
  P.bvx, P.bvy = P.vx * 0.7, max(P.vy, 0) + 220
  P.spin = (P.vx >= 0 and -1 or 1) * 9
  P.bx, P.by, P.bang = P.x, P.y + 6, P.ang
  P.bdx, P.bdy = P.vx * 1.1 + 40, 300
  P.ry = P.y
  burst(P.x, P.y + 10, 10, 0xC8C0B0, 160)
end

-- Touching down on the ground or a rail: true if the landing holds.
local function touch_down(ground_ang)
  if P.flip > 0 then bail(_("Unfinished flip!")); return false end
  if abs(wrap(P.ang - ground_ang)) > LAND_TOL then bail(_("Bad landing!")); return false end
  finish_grab()
  local flips = floor((abs(P.rot) + 1.0) / TAU)
  if flips > 0 then
    -- Turning anticlockwise is a backflip riding right, a frontflip riding left.
    local back = (P.rot > 0) == (P.vx >= 0)
    local name = back and _("Backflip") or _("Frontflip")
    if flips == 2 then
      name = back and _("Double Backflip") or _("Double Frontflip")
    elseif flips > 2 then
      name = string.format(back and _("%dx Backflip") or _("%dx Frontflip"), flips)
    end
    add_trick(name, 600 * flips + (flips > 1 and 400 or 0), "flip")
  end
  if P.airt > 1.3 then add_trick(_("Big Air"), 200) end
  P.rot, P.airt = 0, 0
  return true
end

local function take_off(vy)
  P.mode = "air"
  P.vy = vy
  P.airt, P.rot, P.grabbed = 0, 0, false
  -- Left or Right held from the ground (pushing, braking) turns the
  -- skater only once pressed again in the air.
  P.lockl, P.lockr = left_held(), right_held()
end

-- Physics -----------------------------------------------------------------

local function ground_step(h, ctrl)
  local s = seg_slope(P.x)
  local th = atan(s)
  local ax = -G * sin(th) * cos(th)
  local pushing = false
  if ctrl and right_held() and P.vx < PUSH_MAX then
    ax = ax + PUSH; pushing = true
  end
  if (ctrl and left_held()) or state == "finish" then
    if abs(P.vx) < BRAKE * h then P.vx = 0 else ax = ax - sign(P.vx) * BRAKE end
  end
  ax = ax - sign(P.vx) * (ROLL + DRAG * P.vx * P.vx)
  local vx = P.vx + ax * h
  if not pushing and abs(s) < 0.01 and abs(vx) < 4 then vx = 0 end
  P.vx = clamp(vx, -VMAX, VMAX)
  if pushing then P.pushph = P.pushph + h * 9 end

  local nx = P.x + P.vx * h
  if nx < 20 or nx > LEN - 40 then P.vx = 0; return end
  -- A face steeper than about 70 degrees in the way is a wall: a bail
  -- when hit fast, else the skater bounces back off it, enough to push
  -- off again and ollie up.
  local ns = seg_slope(nx)
  if (P.vx > 0 and ns > 2.5) or (P.vx < 0 and ns < -2.5) then
    if abs(P.vx) > 90 then
      bail(_("Hit the curb!"))
    else
      P.vx = -sign(P.vx) * max(60, abs(P.vx) * 0.5)
    end
    return
  end
  local vy = P.vx * s
  local by = P.y + vy * h     -- carried on along the slope it is on
  local gy = ground(nx)
  P.x = nx
  -- The ground drops more than 2 pixels below that in one step only at
  -- an edge (a lip, a stair, a gap): there the skater takes off. A smooth
  -- crest bends less than that, so the board stays on it.
  if by > gy + 2 then
    P.y = by
    take_off(vy)
  else
    P.y = gy
    local target = atan(ns)
    P.ang = P.ang + wrap(target - P.ang) * min(1, h * 20)
    safe_y = gy
  end
end

local function grind_step(h)
  local r = P.rail
  local s = (r.y2 - r.y1) / (r.x2 - r.x1)
  local th = atan(s)
  local ax = -G * sin(th) * cos(th) - sign(P.vx) * 40
  P.vx = clamp(P.vx + ax * h, -VMAX, VMAX)
  P.x = P.x + P.vx * h
  P.grindt = P.grindt + h
  P.ang = P.ang + wrap(th - P.ang) * min(1, h * 20)
  if P.x > r.x2 or P.x < r.x1 or abs(P.vx) < 20 then
    P.y = rail_y(r, clamp(P.x, r.x1, r.x2))
    end_grind()
    take_off(P.vx * s)
  else
    P.y = rail_y(r, P.x)
    safe_y = P.y
    if math.random() < h * 25 then
      particles[#particles + 1] = {
        x = P.x - 8 * sign(P.vx), y = P.y, vx = -P.vx * 0.3 + (math.random() - 0.5) * 80,
        vy = math.random() * 120, life = 0.3, colour = 0xFFD040,
      }
    end
  end
end

local function air_step(h, ctrl)
  local ox, oy = P.x, P.y
  P.vy = max(P.vy - G * h, -VFALL)
  P.x = clamp(P.x + P.vx * h, 20, LEN - 40)
  P.y = P.y + P.vy * h
  P.airt = P.airt + h

  -- Turning: the player flips; left alone, the body leans with the flight.
  local turning = false
  local l, r = left_held(), right_held()
  if not l then P.lockl = false end
  if not r then P.lockr = false end
  if ctrl and l and not P.lockl then
    P.ang = P.ang + ROT * h; P.rot = P.rot + ROT * h; turning = true
  end
  if ctrl and r and not P.lockr then
    P.ang = P.ang - ROT * h; P.rot = P.rot - ROT * h; turning = true
  end
  if not turning and abs(wrap(P.ang)) < 1.2 then
    local target = clamp(atan(P.vy, abs(P.vx) + 1) * 0.7, -0.6, 0.6)
    if P.vx < 0 then target = -target end
    local d = wrap(target - P.ang)
    P.ang = P.ang + clamp(d, -2.5 * h, 2.5 * h)
  end

  -- Board tricks.
  if P.flip > 0 then
    P.flip = P.flip - h
    if P.flip <= 0 then
      P.flip = 0
      add_trick(P.fliptype == "kick" and _("Kickflip") or _("Shove-it"),
                P.fliptype == "kick" and 150 or 120)
    end
  end
  if ctrl and grab_held() and P.flip == 0 then
    P.grab = true
    P.grabt = P.grabt + h
  elseif P.grab then
    finish_grab()
  end

  -- The rail just left (stalled on it, or jumped off) is not landed on
  -- again until the skater is off its ends or has risen clear above it.
  local off = P.offrail
  if off and (P.x < off.x1 or P.x > off.x2 or P.y > rail_y(off, P.x) + 8) then
    P.offrail, off = nil, nil
  end

  -- Onto a rail, coming down on it.
  if P.vy <= 0 then
    for _k, r in ipairs(rails) do
      if r ~= off and P.x >= r.x1 and P.x <= r.x2 then
        local ry = rail_y(r, P.x)
        local pry = rail_y(r, clamp(ox, r.x1, r.x2))
        if oy >= pry - 0.5 and P.y <= ry then
          P.y = ry
          if touch_down(atan((r.y2 - r.y1) / (r.x2 - r.x1))) then
            P.mode, P.rail, P.grindt = "grind", r, 0
            P.vy = 0
            burst(P.x, P.y, 6, 0xFFD040, 120)
          end
          return
        end
      end
    end
  end

  -- Into the ground.
  local gy = ground(P.x)
  if P.y <= gy then
    if gy - oy > 12 then        -- flew into a face: stop in front of it
      P.x, P.y = ox, oy
      bail(_("Hit the wall!"))
      return
    end
    P.y = gy
    P.offrail = nil
    local gang = atan(seg_slope(P.x))
    local fall = -P.vy
    if touch_down(gang) then
      -- Keep the part of the speed along the slope.
      local c, s = cos(gang), sin(gang)
      local along = P.vx * c + P.vy * s
      P.vx = clamp(along * c, -VMAX, VMAX)
      P.vy = 0
      P.mode = "ground"
      P.ang = gang
      P.squash = clamp(fall / 600, 0.3, 1)
      burst(P.x, P.y, floor(4 + fall / 80), 0xD8D0C0, 90)
      bank()
      safe_y = gy
    end
    return
  end

  if kind_at(P.x) == PIT and P.y < (pitrim[floor(P.x / STEP) + 1] or 0) - 120 then
    bail(_("Fell in the gap!"))
  end
end

-- Moving the tumbling skater or the board along: ground more than 12
-- pixels above where it is would be a wall, and it stops in front of it.
local function into_wall(x, y)
  return ground(x) - y > 12
end

local function bail_step(h)
  -- The skater.
  P.bvy = max(P.bvy - G * h, -VFALL)
  local nx = clamp(P.x + P.bvx * h, 20, LEN - 40)
  if into_wall(nx, P.y) then P.bvx = 0 else P.x = nx end
  P.y = P.y + P.bvy * h
  local gy = ground(P.x)
  if P.y <= gy then
    P.y = gy
    P.bvy = 0
    P.bvx = P.bvx * (1 - min(1, h * 3))
    P.spin = P.spin * (1 - min(1, h * 6))
    P.ang = P.ang + wrap(-pi / 2 * sign(P.spin + 0.001) - P.ang) * min(1, h * 8)
  else
    P.ang = P.ang + P.spin * h
  end
  -- The board.
  P.bdy = max(P.bdy - G * h, -VFALL)
  local nbx = clamp(P.bx + P.bdx * h, 0, LEN)
  if into_wall(nbx, P.by) then P.bdx = -P.bdx * 0.3 else P.bx = nbx end
  P.by = P.by + P.bdy * h
  P.bang = P.bang + 14 * h
  local bgy = ground(P.bx)
  if P.by <= bgy then
    P.by = bgy
    if P.bdy < -150 then P.bdy = -P.bdy * 0.35 else P.bdy = 0 end
    P.bdx = P.bdx * (1 - min(1, h * 2))
    P.bang = atan(seg_slope(P.bx))
  end
end

-- Things to act on once, at the start of a frame.
local function actions()
  local jump = pressed[SC.space] or pressed[SC.up] or pressed[SC.w]
  local kick, shove = pressed[SC.z], pressed[SC.x]
  if P.mode == "ground" and (jump or kick or shove) then
    take_off(P.vx * seg_slope(P.x) + OLLIE)
    add_trick(_("Ollie"), 25)
    burst(P.x - 10, P.y, 4, 0xD8D0C0, 70)
  elseif P.mode == "grind" and (jump or kick or shove) then
    local r = P.rail
    local s = (r.y2 - r.y1) / (r.x2 - r.x1)
    end_grind()
    take_off(P.vx * s + OLLIE * 0.85)
  end
  if P.mode == "air" and P.flip == 0 and not P.grab and (kick or shove) then
    P.flip, P.fliptype = FLIP_T, kick and "kick" or "shove"
  end
end

-- The camera leads the skater a little and follows smoothly.
local function follow(dt)
  local tx = P.x - 220 + clamp(P.vx * 0.3, -80, 140)
  local ty = clamp(P.y, safe_y - 140, safe_y + 60) + 40   -- keep the ground in view
  camx = clamp(camx + (tx - camx) * min(1, dt * 5), 0, LEN - W)
  camy = camy + (ty - camy) * min(1, dt * 4)
end

local function update(dt)
  anim_t = anim_t + dt

  for i = #particles, 1, -1 do
    local q = particles[i]
    q.life = q.life - dt
    if q.life <= 0 then
      table.remove(particles, i)
    else
      q.vy = q.vy - G * 0.5 * dt
      q.x, q.y = q.x + q.vx * dt, q.y + q.vy * dt
    end
  end
  for i = #popups, 1, -1 do
    local p = popups[i]
    p.t = p.t + dt
    if p.t > 1.4 then table.remove(popups, i) end
  end

  if state == "intro" then
    intro_t = intro_t - dt
    if intro_t <= 0 then
      state = "play"
      if game then game.add_stat("runs") end
    end
    pressed = {}
    follow(dt)
    return
  end

  if state == "finish" or state == "timeup" then end_t = end_t + dt end
  local ctrl = state == "play"
  if ctrl then
    time_left = time_left - dt
    if time_left <= 0 then
      time_left = 0
      end_run("timeup")
      ctrl = false
    end
  end
  if ctrl then actions() end
  pressed = {}

  -- Small steps, so nothing moves more than 3 pixels in one. Every speed
  -- is bounded (VMAX along, an ollie up, VFALL down), so n stays small.
  local sp = max(abs(P.vx), abs(P.vy))
  if P.mode == "bail" then sp = max(abs(P.bvx), abs(P.bvy), abs(P.bdx), abs(P.bdy)) end
  local n = max(1, ceil(sp * dt / 3))
  local h = dt / n
  for _k = 1, n do
    local m = P.mode
    if m == "ground" then ground_step(h, ctrl)
    elseif m == "air" then air_step(h, ctrl)
    elseif m == "grind" then grind_step(h)
    else bail_step(h) end
  end
  P.squash = max(0, P.squash - dt * 3)

  if P.mode == "bail" then
    P.bailt = P.bailt + dt
    if P.bailt > 1.8 then
      if state == "play" then
        -- Back to the last checkpoint, the cones after it standing again.
        reset_player(cp_x)
        for _k, c in ipairs(cones) do
          if c.x > cp_x then c.hit = false end
        end
        snap_camera()
      else
        P.mode = "ground"; P.y = ground(P.x); P.ang = 0; P.vx = 0
      end
    end
  elseif state == "play" then
    -- Coins, cones, checkpoints, the finish: only while the run is on.
    local mx, my = P.x, P.y + 26
    for _k, c in ipairs(coins) do
      if not c.taken and abs(c.x - mx) < 18 and abs(c.y - my) < 30 then
        c.taken = true
        coins_got = coins_got + 1
        score = score + 50
        burst(c.x, c.y, 5, 0xFFE070, 80)
        if coins_got == #coins then achieve("coins") end
      end
    end
    for _k, c in ipairs(cones) do
      if not c.hit and abs(c.x - P.x) < 11 and P.y < ground(c.x) + 22 then
        c.hit = true
        if not c.knocked then     -- each cone once a run, though it stands up again
          c.knocked, cones_down = true, cones_down + 1
          if cones_down == #cones then achieve("cones") end
        end
        bail(_("Hit a cone!"))
        break
      end
    end
    if P.mode ~= "bail" then
      for _k, cp in ipairs(checkpoints) do
        if cp > cp_x and P.x >= cp and P.mode == "ground" then
          cp_x = cp
          popup(_("Checkpoint"), cp, P.y + 90, 0x80FF90)
        end
      end
      if P.x >= finish_x then
        finish_bonus = floor(time_left) * 25
        score = score + finish_bonus
        end_run("finish")
        burst(P.x, P.y + 30, 20, 0xFFE070, 220)
      end
    end
  end

  follow(dt)
end

-- Drawing -----------------------------------------------------------------

local function sx(x) return floor(x - camx) end
local function sy(y) return floor(BASE - (y - camy)) end

-- A thick line, as small squares along it.
local function line(x1, y1, x2, y2, r, colour)
  local dx, dy = x2 - x1, y2 - y1
  local n = max(1, floor(max(abs(dx), abs(dy)) / max(1, r * 0.8)))
  local size = floor(r * 2 + 0.5)
  for i = 0, n do
    local t = i / n
    w:fill(floor(x1 + dx * t - r), floor(y1 + dy * t - r), size, size, colour)
  end
end

local function shadow_text(x, y, s, colour, scale)
  w:text(x + 1, y + 1, s, 0x000000, scale)
  w:text(x, y, s, colour, scale)
end

local function centred(y, s, colour, scale)
  shadow_text((W - w:textwidth(s, scale)) // 2, y, s, colour, scale)
end

-- The sky, from deep blue to haze.
local SKY_BANDS = 16
local sky = {}
for i = 0, SKY_BANDS - 1 do
  local t = i / (SKY_BANDS - 1)
  sky[i] = rgb(70 + 140 * t, 140 + 90 * t, 225 + 20 * t)
end

-- Background buildings, the same every lap of BUILD_PERIOD pixels.
local BUILD_PERIOD = 1800
local buildings = {}
do
  local seed = 12345
  local function rnd(n)
    seed = (seed * 1103515245 + 12345) % 2147483648
    return seed % n
  end
  local x = 0
  while x < BUILD_PERIOD - 60 do
    local bw = 50 + rnd(60)
    local shade = 150 + rnd(40)
    buildings[#buildings + 1] = {
      x = x, w = bw, h = 60 + rnd(120), seed = rnd(1000),
      colour = rgb(shade * 0.62, shade * 0.7, shade * 0.86),
      lit = rgb(shade * 0.85, shade * 0.9, shade),
    }
    x = x + bw + 6 + rnd(30)
  end
end

local function draw_background()
  local bh = H / SKY_BANDS
  for i = 0, SKY_BANDS - 1 do
    local ya = floor(i * bh)
    w:fill(0, ya, W, floor((i + 1) * bh) - ya, sky[i])
  end
  w:ellipse(520, 66, 34, 34, 0xFFF6C8)
  w:ellipse(520, 66, 26, 26, 0xFFFBE8)

  -- Clouds, far away.
  local cxo = camx * 0.06
  for i = 0, 5 do
    local x = (i * 260 + 90 - cxo) % 1560 - 120
    local y = 40 + (i * 37) % 70
    w:ellipse(floor(x), y, 34, 12, 0xF4F8FC)
    w:ellipse(floor(x + 26), y - 7, 24, 12, 0xF4F8FC)
    w:ellipse(floor(x - 22), y + 2, 20, 9, 0xF4F8FC)
  end

  -- The city.
  local base = floor(300 + camy * 0.15)
  local off = camx * 0.25
  local lap0 = floor(off / BUILD_PERIOD)
  for lap = lap0, lap0 + 1 do
    for _k, b in ipairs(buildings) do
      local x = floor(lap * BUILD_PERIOD + b.x - off)
      if x < W and x + b.w > 0 then
        local top = base - b.h
        w:fill(x, top, b.w, H - top, b.colour)
        local s = b.seed
        for wy = top + 10, base - 16, 18 do
          for wx = x + 8, x + b.w - 14, 14 do
            s = (s * 37 + 11) % 101
            if s < 40 then w:fill(wx, wy, 6, 8, b.lit) end
          end
        end
      end
    end
  end

  -- Hills, nearer.
  local hb = floor(330 + camy * 0.35)
  local hoff = camx * 0.45
  for x = 0, W - 1, 8 do
    local hx = x + hoff
    local top = hb - floor(30 + 22 * sin(hx * 0.004) + 14 * sin(hx * 0.011 + 1))
    if top < H then w:fill(x, top, 8, H - top, 0x6E9E58) end
  end
end

local function draw_ground()
  local start = floor(camx / STEP) * STEP
  for wx = start, floor(camx) + W, STEP do
    local x = sx(wx)
    local i = floor(wx / STEP) + 1
    local k = kind[i]
    if k == PIT then
      local top = sy(pitrim[i] or 0) + 8
      if top < H then w:fill(x, max(0, top), STEP, H - max(0, top), 0x24242C) end
    elseif k then
      local top = sy(ground(wx + 2))
      if top < H then
        local t0 = max(0, top)
        if k == WOOD then
          w:fill(x, t0, STEP, H - t0, 0xB07A48)
          w:fill(x, top, STEP, 3, 0xDDB070)
          if wx % 48 < STEP then w:fill(x, top + 3, 2, H - top, 0x8A5A32) end
        else
          w:fill(x, t0, STEP, H - t0, 0x7A7A84)
          w:fill(x, top, STEP, 22, 0x9C9CA6)
          w:fill(x, top, STEP, 3, 0xD4D4DC)
          if wx % 160 < STEP then w:fill(x, top + 3, 2, 19, 0x6E6E78) end
        end
      end
    end
  end
end

local function draw_rails()
  for _k, r in ipairs(rails) do
    if r.x2 > camx - 20 and r.x1 < camx + W + 20 then
      -- Posts down to the ground.
      local n = max(1, floor((r.x2 - r.x1) / 90))
      for i = 0, n do
        local x = r.x1 + (r.x2 - r.x1) * i / n
        local top, bot = sy(rail_y(r, x)), sy(ground(x))
        if bot > top then w:fill(sx(x) - 1, top, 3, bot - top, 0x50545C) end
      end
      line(sx(r.x1), sy(r.y1) + 1, sx(r.x2), sy(r.y2) + 1, 2, 0x5A5E66)
      line(sx(r.x1), sy(r.y1), sx(r.x2), sy(r.y2), 1.5, 0xE0E4EC)
    end
  end
end

local function draw_things()
  -- Checkpoint flags.
  for i, cp in ipairs(checkpoints) do
    if i > 1 and cp > camx - 40 and cp < camx + W + 40 then
      local x, y = sx(cp), sy(ground(cp))
      w:fill(x, y - 56, 3, 56, 0xE8E8E8)
      local col = cp <= cp_x and 0x40D060 or 0xE05040
      local wave = floor(2 * sin(anim_t * 6 + i))
      w:fill(x + 3, y - 56 + wave, 22, 13, col)
      w:fill(x + 3, y - 56 + wave, 22, 2, 0xFFFFFF)
    end
  end
  -- The finish.
  if finish_x > camx - 80 and finish_x < camx + W + 80 then
    local x, y = sx(finish_x), sy(ground(finish_x))
    for k = 0, 5 do
      for j = 0, 1 do
        local col = (k + j) % 2 == 0 and 0x101010 or 0xFFFFFF
        w:fill(x - 6 + j * 6, y - 3 + k * 3 - 15, 6, 3, col)
      end
    end
    w:fill(x - 40, y - 110, 4, 110, 0xD0D0D0)
    w:fill(x + 40, y - 110, 4, 110, 0xD0D0D0)
    for k = 0, 13 do
      for j = 0, 2 do
        local col = (k + j) % 2 == 0 and 0x101010 or 0xFFFFFF
        w:fill(x - 40 + k * 6, y - 118 + j * 6, 6, 6, col)
      end
    end
    local s = _("FINISH")
    shadow_text(x + 2 - w:textwidth(s, 2) // 2, y - 140, s, 0xFFE060, 2)
  end
  -- Cones.
  for _k, c in ipairs(cones) do
    if c.x > camx - 30 and c.x < camx + W + 30 then
      local x, y = sx(c.x), sy(ground(c.x))
      if c.hit then
        w:fill(x - 4, y - 8, 22, 8, 0xF07020)
        w:fill(x + 4, y - 8, 4, 8, 0xFFFFFF)
      else
        w:fill(x - 10, y - 3, 20, 3, 0xD05010)
        w:trapezoid(x, y - 24, 2, x, y - 3, 8, 0xF07020)
        w:fill(x - 5, y - 15, 10, 4, 0xFFFFFF)
      end
    end
  end
  -- Coins.
  for i, c in ipairs(coins) do
    if not c.taken and c.x > camx - 20 and c.x < camx + W + 20 then
      local x, y = sx(c.x), sy(c.y)
      local rx = floor(7 * abs(cos(anim_t * 4 + i * 0.7))) + 1
      w:ellipse(x, y, rx, 8, 0xC89010)
      if rx > 2 then w:ellipse(x, y, rx - 2, 6, 0xFFD43A) end
    end
  end
end

-- The board, centred on (x, y) at the wheels' bottom, turned by ang.
local DECK, GRIP, WHEEL, TRUCK = 0x8A5530, 0x26262A, 0xF4E9C8, 0xA0A4AC

local function draw_board(x, y, ang, lift, flip, fliptype)
  local ox, oy = x - camx, BASE - (y - camy)
  local c, s = cos(ang), sin(ang)
  local function T(lx, ly) return ox + lx * c - ly * s, oy - (lx * s + ly * c) end
  local function L(ax, ay, bx, by, r, col)
    local x1, y1 = T(ax, ay)
    local x2, y2 = T(bx, by)
    line(x1, y1, x2, y2, r, col)
  end
  local len, face = 17, 1
  if flip and fliptype == "shove" then len = 17 * max(0.15, abs(cos(pi * flip))) end
  if flip and fliptype == "kick" then face = cos(TAU * flip) end
  local dy = 6 + lift
  local up = face >= 0 and 1 or -1
  if abs(face) > 0.3 then
    for _k, wx in ipairs({ -len * 0.62, len * 0.62 }) do
      L(wx, dy, wx, dy - 2.5 * up, 1, TRUCK)
      local px, py = T(wx, dy - 3.5 * up)
      w:ellipse(floor(px), floor(py), 3, 3, WHEEL)
    end
  end
  local thick = 1 + abs(face) * 0.6
  L(-len, dy, len, dy, thick, DECK)
  L(len, dy, len + 4, dy + 3 * up, thick, DECK)
  L(-len, dy, -len - 4, dy + 3 * up, thick, DECK)
  if abs(face) > 0.3 then L(-len, dy + 1.5 * up, len, dy + 1.5 * up, 1, GRIP) end
end

local SKIN, SHIRT, PANTS, SHOE, HELMET = 0xF0C49C, 0xD8473A, 0x2E4C7C, 0xF2F2F2, 0x2A6FD0

-- The skater, standing on a board at (x, y), turned by ang.
-- pose: crouch (0..1), lift (feet above the deck), push (a phase, or nil),
-- arms ("ride", "out", "grab", "flail").
local function draw_body(x, y, ang, pose)
  local ox, oy = x - camx, BASE - (y - camy)
  local c, s = cos(ang), sin(ang)
  local function T(lx, ly) return ox + lx * c - ly * s, oy - (lx * s + ly * c) end
  local function L(ax, ay, bx, by, r, col)
    local x1, y1 = T(ax, ay)
    local x2, y2 = T(bx, by)
    line(x1, y1, x2, y2, r, col)
  end
  local k = pose.crouch or 0.2
  local lift = pose.lift or 0
  local hipx, hipy = -1, 36 - 13 * k
  local bfx, bfy = -9, 9 + lift
  local ffx, ffy = 9, 9 + lift
  if pose.push then
    bfx = -12 - 9 * sin(pose.push)
    bfy = 1 + max(0, 6 * cos(pose.push))
    hipy = hipy - 3
  end
  local function knee(fx, fy) return (fx + hipx) / 2 + 4 + 4 * k, (fy + hipy) / 2 end
  local shx, shy = hipx + 3 + 6 * k, hipy + 18 - 3 * k
  local hx, hy = shx + 2 + k, shy + 9

  local bh = { shx - 11, shy - 11 }          -- hands: back, front
  local fh = { shx + 12, shy - 7 }
  if pose.arms == "out" then
    bh = { shx - 17, shy + 3 }; fh = { shx + 17, shy + 5 }
  elseif pose.arms == "grab" then
    bh = { shx - 12, shy + 9 }; fh = { 3, 9 + lift }
  elseif pose.arms == "flail" then
    local a = anim_t * 14
    bh = { shx - 10 + 4 * sin(a), shy + 10 }; fh = { shx + 10, shy + 9 + 4 * cos(a) }
  end

  local function arm(hand)
    local ex, ey = (shx + hand[1]) / 2, (shy + hand[2]) / 2 - 3
    L(shx, shy, ex, ey, 2, SHIRT)
    L(ex, ey, hand[1], hand[2], 2, SKIN)
  end
  local function leg(fx, fy)
    local kx, ky = knee(fx, fy)
    L(hipx, hipy, kx, ky, 3, PANTS)
    L(kx, ky, fx, fy, 2.5, PANTS)
    L(fx - 3, fy, fx + 4, fy, 2, SHOE)
  end

  arm(bh)
  leg(bfx, bfy)
  L(hipx, hipy, shx, shy, 4, SHIRT)
  leg(ffx, ffy)
  local px, py = T(hx, hy)
  w:ellipse(floor(px), floor(py), 7, 7, HELMET)
  px, py = T(hx + 2, hy - 2)
  w:ellipse(floor(px), floor(py), 4, 4, SKIN)
  arm(fh)
end

local function draw_skater()
  local m = P.mode
  if m == "bail" then
    draw_board(P.bx, P.by, P.bang, 0)
    draw_body(P.x, P.y, P.ang, { crouch = 0.8, arms = "flail" })
    return
  end
  local flip = P.flip > 0 and 1 - P.flip / FLIP_T or nil
  local lift = flip and 8 * sin(pi * flip) or 0
  draw_board(P.x, P.y, P.ang, lift, flip, P.fliptype)
  local pose
  if m == "ground" then
    local pushing = state == "play" and right_held() and P.vx < PUSH_MAX
    pose = { crouch = 0.2 + 0.6 * P.squash, push = pushing and P.pushph or nil }
  elseif m == "grind" then
    pose = { crouch = 0.35, arms = "out" }
  elseif P.grab then
    pose = { crouch = 0.85, arms = "grab", lift = lift }
  else
    pose = { crouch = 0.55, lift = lift }
  end
  draw_body(P.x, P.y, P.ang, pose)
end

local function clock_text(sec)
  local s = ceil(sec)
  return string.format("%d:%02d", s // 60, s % 60)
end

-- A run's time, as 0:42.31.
local function run_time_text(sec)
  local cs = floor(sec * 100 + 0.5)
  return string.format("%d:%02d.%02d", cs // 6000, cs // 100 % 60, cs % 100)
end

local function draw_hud()
  shadow_text(10, 8, string.format(_("SCORE %d"), score), 0xFFFFFF, 2)
  shadow_text(10, 30, string.format(_("Coins %d/%d"), coins_got, #coins), 0xFFE060, 1)
  local t = clock_text(time_left)
  local tc = (time_left < 15 and floor(anim_t * 4) % 2 == 0) and 0xFF5040 or 0xFFFFFF
  shadow_text(W - w:textwidth(t, 2) - 10, 8, t, tc, 2)

  -- How far along the park.
  local x0, bw = 230, 180
  w:fill(x0 - 1, 13, bw + 2, 6, 0x182030)
  w:fill(x0, 14, bw, 4, 0x506078)
  for _k, cp in ipairs(checkpoints) do
    w:fill(x0 + floor(bw * cp / finish_x), 11, 1, 10, cp <= cp_x and 0x60E070 or 0xA0A8B8)
  end
  w:fill(x0 + bw - 1, 9, 3, 14, 0xFFFFFF)
  local f = clamp(P.x / finish_x, 0, 1)
  w:fill(x0 + floor(bw * f) - 3, 12, 7, 8, 0xFFD040)

  -- The combo going on.
  local n = #combo.names
  if n > 0 then
    local first = max(1, n - 3)
    local s = table.concat(combo.names, " + ", first, n)
    if first > 1 then s = "... + " .. s end
    centred(36, s, 0xFFFFFF, 1)
    centred(50, string.format("%d x %d", combo.base, min(n, 10)), 0xFFE060, 2)
  end

  for _k, p in ipairs(popups) do
    local y = sy(p.y + p.t * 34)
    local tw = w:textwidth(p.text, p.scale)
    shadow_text(clamp(sx(p.x) - tw // 2, 4, W - tw - 4), y, p.text, p.colour, p.scale)
  end
end

local function draw_panel(title, title_colour, lines)
  local bw, bh = 460, 64 + #lines * 22
  local bx, by = (W - bw) // 2, (H - bh) // 2 - 10
  w:fill(bx - 3, by - 3, bw + 6, bh + 6, title_colour)
  w:fill(bx, by, bw, bh, 0x101828)
  centred(by + 14, title, title_colour, 2)
  for i, l in ipairs(lines) do
    centred(by + 22 + i * 22, l, i == #lines and 0xB0C0D8 or 0xFFFFFF, i == #lines and 1 or 2)
  end
end

local function draw()
  draw_background()
  draw_ground()
  draw_things()
  draw_rails()
  for _k, q in ipairs(particles) do
    w:fill(sx(q.x) - 1, sy(q.y) - 1, 3, 3, q.colour)
  end
  draw_skater()
  draw_hud()

  if state == "intro" then
    centred(110, _("SKATE PARK"), 0xFFE060, 4)
    centred(160, string.format(_("Reach the finish in %s"), clock_text(TIME_LIMIT)), 0xFFFFFF, 2)
    local n = ceil(intro_t - 0.6)
    centred(196, n > 0 and tostring(n) or _("GO!"), n > 0 and 0xFFFFFF or 0x80FF90, 3)
  elseif state == "finish" then
    local rating = score >= PRO and _("Pro") or score >= AMATEUR and _("Amateur") or _("Rookie")
    local t = run_time_text(TIME_LIMIT - time_left)
    draw_panel(_("FINISH!"), 0xFFD040, {
      string.format(new_best_score and _("Score: %d   New best!") or _("Score: %d"), score),
      string.format(new_best_time and _("Time: %s   New best!") or _("Time: %s"), t),
      string.format(_("Coins: %d of %d"), coins_got, #coins),
      string.format(_("Best combo: %d"), best_combo),
      string.format(_("Time bonus: %d   Bails: %d"), finish_bonus, bails),
      string.format(_("Rating: %s"), rating),
      _("Enter or Start: ride again   Esc: quit"),
    })
  elseif state == "timeup" then
    draw_panel(_("TIME'S UP"), 0xFF6050, {
      string.format(new_best_score and _("Score: %d   New best!") or _("Score: %d"), score),
      string.format(_("Made it %d%% of the way"), floor(100 * clamp(P.x / finish_x, 0, 1))),
      _("Enter or Start: try again   Esc: quit"),
    })
  elseif paused then
    draw_panel(_("PAUSED"), 0x80C0FF, { _("P or Start: go on   R or Back: restart   Esc: quit") })
  end

  if state == "play" and time_left > TIME_LIMIT - 12 and not paused then
    if pad.id then
      centred(H - 30, _("Stick right push   left brake   A ollie   X kickflip   B shove-it"), 0xFFFFFF, 1)
      centred(H - 16, _("Y or a trigger grab (hold)   Stick in the air: flip   Start pause"), 0xFFFFFF, 1)
    else
      centred(H - 30, _("Right push   Left brake   Space ollie   Z kickflip   X shove-it"), 0xFFFFFF, 1)
      centred(H - 16, _("C grab (hold)   Left/Right in the air: flip   P pause   Esc quit"), 0xFFFFFF, 1)
    end
  end
  w:show()
end

-- Main loop ---------------------------------------------------------------

math.randomseed()
new_game()
local running = true
local focused = true

-- A key pressed, or a pad's button standing in for one.
local function press(k)
  if k == SC.esc then
    running = false
  elseif k == SC.p and (state == "play" or state == "intro") then
    paused = not paused
  elseif k == SC.r then
    paused = false
    new_game()
  elseif (state == "finish" or state == "timeup") and (k == SC.enter or k == SC.space) then
    -- A second first, so an ollie pressed at the line does not skip
    -- the results.
    if end_t > 1 then new_game() end
  elseif not paused then
    pressed[k] = true
  end
end

-- The first pad in the standard layout (Settings > Game Controllers can
-- map any other pad to it), read once a frame. Pads are asked, not sent
-- as events: a button counts as pressed in the frame it goes down. A pad
-- plugged in shows up in gfx.pads(); one pulled out drops out of it, and
-- then pad is empty again. Only the window with the focus reads it.
local pad_was = {}            -- the buttons held at the last read
local PAD_KEYS = { a = SC.space, x = SC.z, b = SC.x, back = SC.r }

local function read_pad()
  local p, st
  if focused and gfx.pads then          -- gfx.pads: gfx 1.8 and later
    for _k, q in ipairs(gfx.pads()) do
      if q.standard then p = q; break end
    end
    st = p and gfx.pad(p.id)
  end
  if not st then
    pad, pad_was = {}, {}
    return
  end
  local lx = st.lx or 0
  pad = {
    id = p.id, rumble = p.rumble,
    left = st.left or lx < -0.5,
    right = st.right or lx > 0.5,
    grab = st.y or (st.lt or 0) > 0.5 or (st.rt or 0) > 0.5,
  }
  for button, k in pairs(PAD_KEYS) do
    if st[button] and not pad_was[button] then press(k) end
  end
  if st.start and not pad_was.start then
    press((state == "finish" or state == "timeup") and SC.enter or SC.p)
  end
  pad_was = { a = st.a, b = st.b, x = st.x, back = st.back, start = st.start }
end

local last = gfx.clock()
local next_frame = last

while running do
  local e = w:wait(max(1, floor(next_frame - gfx.clock())))
  if e.type == "close" then
    running = false
  elseif e.type == "key" then
    held[e.scancode] = e.pressed or nil
    if e.pressed then press(e.scancode) end
  elseif e.type == "focus" then
    focused = e.focused
    if not focused then
      held = {}               -- keys let go elsewhere never come back up
      if state == "play" or state == "intro" then paused = true end
    end
  elseif e.type == "mouse" and e.kind == "press" then
    w:focus()
  end

  local now = gfx.clock()
  if running and now >= next_frame then
    local dt = min(0.1, (now - last) / 1000)
    last = now
    read_pad()
    if running and not paused then update(dt) end
    draw()
    next_frame = next_frame + FRAME
    if next_frame < now then next_frame = now + FRAME end
  end
end
w:close()
