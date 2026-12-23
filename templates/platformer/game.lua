-- Plataforma: o corpo do herói é adam.runner; aqui ficam a fase, os itens e os perigos.
local FEEL = {unit=40, run=6.5, jump=3.2, fall=14}
local LOOK = 0.12 -- quanto a câmera se aproxima por quadro

local function restart(s)
  local hero, start = adam.find(s, "hero"), adam.marks(s.map, s.tile, "P")[1]
  hero.x, hero.y, hero.body, hero.move = start.x + 7, start.y + 4, nil, nil
end

local function setup(s)
  s.ready = true
  s.walls = adam.solids(s.map, s.tile)
  s.loot, s.total = adam.marks(s.map, s.tile, "o"), #adam.marks(s.map, s.tile, "o")
  s.spikes = adam.marks(s.map, s.tile, "^")
  s.flag = adam.marks(s.map, s.tile, "F")[1]
  -- A balsa vai e volta entre a primeira e a última marca "m".
  local m = adam.marks(s.map, s.tile, "m")
  s.raft = {from=m[1].x, to=m[#m].x - 80}
  s.walls[#s.walls + 1] = {id="balsa", x=m[1].x, y=m[1].y, w=120, h=14, oneway=true}
  s.cam = {x=480, y=270, w=960, h=540}
  restart(s)
end

local function lose(s)
  s.deaths = s.deaths + 1
  adam.tone(s, 1, {wave="noise", duration=0.25, release=0.2, volume=0.4})
  restart(s)
end

function step(s, input)
  if not s.ready then setup(s) end
  local tap = adam.edges(s, input)
  if tap.restart then
    s.phase, s.coins, s.deaths, s.loot = "play", 0, 0, adam.marks(s.map, s.tile, "o")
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

  s.clock = (s.clock or 0) + 1
  local swing = 0.5 - 0.5 * math.cos(s.clock / 90 * math.pi)
  local raft = s.walls[#s.walls]
  adam.carry(raft, s.raft.from + (s.raft.to - s.raft.from) * swing, raft.y)

  local hero = adam.find(s, "hero")
  local did = adam.runner(hero, input, tap, s.walls, FEEL).did
  if did.jump then adam.tone(s, did.wall and 620 or 520) end
  if did.dash then adam.tone(s, 1, {wave="noise", duration=0.12, release=0.1, volume=0.25}) end

  for j = #s.loot, 1, -1 do
    local c = s.loot[j]
    if adam.overlap(hero, {x=c.x + 8, y=c.y + 8, w=24, h=24}) then
      table.remove(s.loot, j)
      s.coins = s.coins + 1
      adam.tone(s, 880)
    end
  end
  local width, height = #s.map[1] * s.tile, #s.map * s.tile
  local hurt = hero.y > height
  for _, k in ipairs(s.spikes) do
    hurt = hurt or adam.overlap(hero, {x=k.x + 6, y=k.y + 22, w=28, h=18})
  end
  if hurt then lose(s) end
  if adam.overlap(hero, {x=s.flag.x, y=s.flag.y, w=40, h=40}) then
    s.phase = "won"
    adam.tone(s, 1040, {duration=0.5})
  end
  adam.follow(s.cam, hero.x + 60 * ((hero.move or {}).face or 1), hero.y, LOOK, {x=0, y=0, w=width, h=height})
  return s
end
