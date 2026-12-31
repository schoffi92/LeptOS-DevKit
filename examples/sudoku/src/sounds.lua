-- sounds: a few short notes, worked out here (no files). They are handed to
-- the sound service bit by bit, so playing never makes the game wait.
local sounds = { on = true }

local RATE = 22050
local stream, ready, queue = nil, nil, ""

-- Notes { frequency, start (s), length (s) } mixed into 16-bit samples.
local function make(notes, loud)
  local n = 0
  for _, t in ipairs(notes) do n = math.max(n, ((t[2] + t[3]) * RATE) // 1 | 0) end
  local mix = {}
  for i = 1, n do mix[i] = 0 end
  for _, t in ipairs(notes) do
    local from, len = (t[2] * RATE) // 1 | 0, (t[3] * RATE) // 1 | 0
    for i = 1, len do
      local at = (i - 1) / RATE
      local a = math.min(1, i / 90) * math.exp(-5 * i / len) * math.min(1, (len - i) / 200)
      local w = 2 * math.pi * t[1] * at
      mix[from + i] = mix[from + i] + a * (math.sin(w) + 0.25 * math.sin(2 * w) + 0.08 * math.sin(3 * w))
    end
  end
  for i = 1, n do mix[i] = string.pack("<i2", (math.max(-1, math.min(1, mix[i] * loud)) * 32000) // 1 | 0) end
  return table.concat(mix)
end

local list = {
  put = { { { 660, 0, 0.09 } }, 0.16 },
  note = { { { 990, 0, 0.05 } }, 0.10 },
  erase = { { { 330, 0, 0.08 } }, 0.14 },
  wrong = { { { 196, 0, 0.16 }, { 185, 0.09, 0.2 } }, 0.24 },
  unit = { { { 659, 0, 0.12 }, { 880, 0.08, 0.2 } }, 0.18 },
  hint = { { { 784, 0, 0.12 }, { 587, 0.1, 0.16 } }, 0.16 },
  won = { { { 523, 0, 0.25 }, { 659, 0.12, 0.25 }, { 784, 0.24, 0.25 }, { 1047, 0.36, 0.7 }, { 659, 0.36, 0.7 } }, 0.2 },
}
local made = {}

function sounds.play(name)
  if not sounds.on then return end
  if ready == nil then
    local ok, audio = pcall(require, "audio")
    stream = ok and audio.open(RATE, 1, "sudoku") or nil
    ready = stream ~= nil
  end
  if not ready then return end
  made[name] = made[name] or make(list[name][1], list[name][2])
  queue = made[name]
  sounds.feed()
end

function sounds.busy() return queue ~= "" end

function sounds.feed()
  if queue == "" then return end
  local ok, room = pcall(stream.space, stream)
  if not ok or not room then queue, ready = "", false return end
  if room > 0 then
    stream:write(queue:sub(1, room * 2))
    queue = queue:sub(room * 2 + 1)
  end
end

function sounds.stop()
  if stream then pcall(stream.close, stream) end
end

return sounds
