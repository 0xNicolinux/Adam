-- Plataforma com salto variável, coyote time e buffer de salto.
local RUN, GRAVITY, JUMP = 250, 1500, -610
local COYOTE, BUFFER = 6, 7

local function restart(s)
  local hero = adam.find(s, "hero")
  local start = adam.marks(s.map, s.tile, "P")[1]
  hero.x, hero.y = start.x + 8, start.y + 4
  hero.body.vx, hero.body.vy = 0, 0
  s.air, s.wish = 99, 99
end

local function setup(s)
  if s.ready then return end
  s.ready = true
  s.walls = adam.walls(s.map, s.tile)
  s.loot = adam.marks(s.map, s.tile, "o")
  s.spikes = adam.marks(s.map, s.tile, "^")
  s.flag = adam.marks(s.map, s.tile, "F")[1]
  s.total = #s.loot
  s.cam = {x=480, y=270, w=960, h=540}
  restart(s)
end

function step(s, input)
  setup(s)
  local tap = adam.edges(s, input)
  if tap.restart then
    s.phase, s.coins, s.loot = "play", 0, adam.marks(s.map, s.tile, "o")
    restart(s)
    return s
  end
  if s.phase == "title" then
    if tap.start or tap.action then s.phase = "play" end
    return s
  end
  if tap.pause and s.phase ~= "won" then
    s.phase = s.phase == "paused" and "play" or "paused"
  end
  if s.phase ~= "play" then return s end

  local hero = adam.find(s, "hero")
  local body = hero.body
  body.vx = RUN * ((input.right and 1 or 0) - (input.left and 1 or 0))
  s.air = s.air + 1
  s.wish = tap.action and 0 or s.wish + 1
  if s.wish < BUFFER and s.air < COYOTE then
    body.vy, s.wish, s.air = JUMP, 99, 99
    adam.tone(s, 520)
  end
  if not input.action and body.vy < -220 then body.vy = -220 end
  body.vy = math.min(900, body.vy + GRAVITY / 60)
  for _, hit in ipairs(adam.slide(hero, body.vx / 60, body.vy / 60, s.walls)) do
    if hit.ny < 0 then s.air = 0 end
  end
  -- encostado no chão sem colidir neste passo
  if body.vy >= 0 and adam.sweep(hero, 0, 1, s.walls) then s.air = 0 end

  for j = #s.loot, 1, -1 do
    local c = s.loot[j]
    if adam.overlap(hero, {x=c.x+10, y=c.y+10, w=20, h=20}) then
      table.remove(s.loot, j)
      s.coins = s.coins + 1
      adam.tone(s, 880)
    end
  end
  for _, k in ipairs(s.spikes) do
    if adam.overlap(hero, {x=k.x+6, y=k.y+22, w=28, h=18}) then
      s.deaths = s.deaths + 1
      adam.tone(s, 1, {wave="noise", duration=0.25, release=0.2, volume=0.4})
      restart(s)
      break
    end
  end
  if adam.overlap(hero, {x=s.flag.x, y=s.flag.y, w=40, h=40}) then
    s.phase = "won"
    adam.tone(s, 1040, {duration=0.5})
  end
  adam.follow(s.cam, hero.x, hero.y, 0.14, {x=0, y=0, w=#s.map[1]*s.tile, h=#s.map*s.tile})
  return s
end
