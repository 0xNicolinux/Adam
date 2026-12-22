-- Pegue os itens, fuja do perseguidor e chegue à saída. Cada letra do mapa vale 1 metro.
-- H herói, G perseguidor, o item, C saída, b obstáculo, # parede.
local SIZE = 0.56

local function at(s, ch)
  local list = {}
  for _, m in ipairs(adam.marks(s.map, 1, ch)) do
    list[#list+1] = {m.col - 1, m.row - 1}
  end
  return list
end

local function setup(s)
  s.walls = adam.walls(s.map, 1)
  for _, b in ipairs(adam.marks(s.map, 1, "b")) do
    s.walls[#s.walls+1] = {x=b.x+0.15, y=b.y+0.15, w=0.7, h=0.7}
  end
  local chest = at(s, "C")[1]
  s.walls[#s.walls+1] = {x=chest[1]+0.2, y=chest[2]+0.2, w=0.6, h=0.6}
  s.chest, s.coins, s.loot = chest, 0, at(s, "o")
  s.total = #s.loot
  local h, g = at(s, "H")[1], at(s, "G")[1]
  adam.find(s, "hero").position = {h[1], 0, h[2]}
  adam.find(s, "chaser").position = {g[1], 0, g[2]}
  s.face, s.chaserFace, s.time = 0, 0, 0
end

local function play(s, key)
  s.sounds = s.sounds or {}
  s.sounds[#s.sounds+1] = {key=key, volume=0.6}
end

-- Caixa de colisão de um personagem, no plano X/Z, a partir do centro.
local function walk(s, p, dx, dz)
  local corner = 0.5 - SIZE/2
  local box = {x=p[1]+corner, y=p[3]+corner, w=SIZE, h=SIZE}
  adam.slide(box, dx, dz, s.walls)
  p[1], p[3] = box.x - corner, box.y - corner
end

local function chase(s, chaser, hero)
  local grid = {}
  for row, line in ipairs(s.map) do
    grid[row] = {}
    for col = 1, #line do
      local ch = line:sub(col, col)
      grid[row][col] = (ch == "#" or ch == "b" or ch == "C") and 1 or 0
    end
  end
  local function cell(v) return math.floor(v + 0.5) + 1 end
  local path = adam.path(grid, cell(chaser[1]), cell(chaser[3]), cell(hero[1]), cell(hero[3]))
  local target = path and path[2] and {path[2].x - 1, 0, path[2].y - 1} or hero
  local dx, dz = adam.normalize(target[1] - chaser[1], target[3] - chaser[3])
  if dx ~= 0 or dz ~= 0 then s.chaserFace = math.deg(math.atan(dx, dz)) end
  local step = (1.5 + s.coins * 0.2) / 60
  walk(s, chaser, dx * step, dz * step)
end

function step(s, input)
  if not s.walls then setup(s) end
  local tap = adam.edges(s, input)
  if s.phase ~= "play" and s.phase ~= "paused" then
    if tap.start or tap.action or tap.restart then setup(s) s.phase = "play" end
    return s
  end
  if tap.restart then setup(s) s.phase = "play" return s end
  if tap.pause then s.phase = s.phase == "paused" and "play" or "paused" end
  if s.phase == "paused" then return s end
  s.time = s.time + 1

  local hero = adam.find(s, "hero").position
  local dx, dz = adam.normalize(
    (input.right and 1 or 0) - (input.left and 1 or 0),
    (input.down and 1 or 0) - (input.up and 1 or 0))
  if dx ~= 0 or dz ~= 0 then
    s.face = math.deg(math.atan(dx, dz))
    local speed = input.boost and 4.2 or 3
    walk(s, hero, dx * speed / 60, dz * speed / 60)
  end
  for j = #s.loot, 1, -1 do
    local c = s.loot[j]
    if adam.distance3(hero, {c[1], 0, c[2]}) < 0.55 then
      table.remove(s.loot, j)
      s.coins = s.coins + 1
      play(s, "coin")
    end
  end
  local chaser = adam.find(s, "chaser").position
  if s.time > 90 then chase(s, chaser, hero) end
  if adam.distance3(hero, chaser) < 0.6 then
    s.phase = "lost"
    play(s, "hurt")
  elseif s.coins == s.total and adam.distance3(hero, {s.chest[1], 0, s.chest[2]}) < 1.05 then
    s.phase = "won"
    play(s, "win")
  end
  return s
end
