-- Defesa de torres em grade: rota fixa, ondas, alvo "quem andou mais" e loja.
local COLS, ROWS = 16, 9

local function setup(s)
  if s.ready then return end
  s.ready = true
  s.initial = {coins=s.coins, lives=s.lives}
  s.road, s.points = {}, {}
  for i, p in ipairs(s.path) do
    s.points[i] = {x=p[1]*s.cell, y=p[2]*s.cell}
    local q = s.path[i+1]
    if q then
      local dx, dy = adam.normalize(q[1]-p[1], q[2]-p[2])
      local x, y = p[1], p[2]
      while x ~= q[1] or y ~= q[2] do
        s.road[x .. "," .. y] = true
        x, y = x + math.floor(dx), y + math.floor(dy)
      end
    end
  end
  local last = s.path[#s.path]
  s.road[last[1] .. "," .. last[2]] = true
  s.menu, s.waves, s.shots, s.serial = {}, {}, {}, 0
  s.cursor, s.kind = {x=2, y=3}, 1
end

local function reset(s)
  for i = #s.entities, 1, -1 do
    if s.entities[i].id ~= "base" then table.remove(s.entities, i) end
  end
  s.coins, s.lives, s.phase = s.initial.coins, s.initial.lives, "play"
  s.menu, s.waves, s.shots, s.serial = {}, {}, {}, 0
  s.cursor, s.kind = {x=2, y=3}, 1
end

local function list(s, key)
  local out = {}
  adam.each(s, key, function(e) out[#out+1] = e end)
  return out
end

local function build(s)
  local name = s.order[s.kind]
  local spec = s.types[name]
  local x, y = s.cursor.x, s.cursor.y
  local id = "t" .. x .. "_" .. y
  if s.road[x .. "," .. y] or y == 0 or adam.find(s, id) or s.coins < spec.cost then
    adam.tone(s, 160)
    return
  end
  s.coins = s.coins - spec.cost
  adam.tone(s, 520)
  adam.spawn(s, {id=id, tower=name, x=x*s.cell, y=y*s.cell, w=s.cell, h=s.cell})
end

function step(s, input)
  setup(s)
  local tap = adam.edges(s, input)
  if tap.restart then reset(s) end
  if s.phase == "title" then
    s.buttons = {{id="start", x=380, y=300, w=200, h=50}}
    if adam.menu(s.menu, s.buttons, tap, input) then s.phase = "play" end
    return s
  end
  if s.phase ~= "play" then return s end

  local c = s.cursor
  c.x = adam.clamp(c.x + (tap.right and 1 or 0) - (tap.left and 1 or 0), 0, COLS-1)
  c.y = adam.clamp(c.y + (tap.down and 1 or 0) - (tap.up and 1 or 0), 1, ROWS-1)
  local px, py = input.pointerX, input.pointerY
  if px and (px ~= s.px or py ~= s.py or tap.click) then
    c.x = adam.clamp(math.floor(px / s.cell), 0, COLS-1)
    c.y = adam.clamp(math.floor(py / s.cell), 1, ROWS-1)
  end
  s.px, s.py = px, py
  if tap.secondary or tap.rightClick then s.kind = s.kind % #s.order + 1 end
  if tap.action or tap.click then build(s) end

  local kind = adam.waves(s.waves, s.waveList, #list(s, "enemy"))
  if kind then
    local spec = s.kinds[kind]
    s.serial = s.serial + 1
    local start = s.points[1]
    adam.spawn(s, {id="e" .. s.serial, enemy=kind, hp=spec.hp,
                    x=start.x, y=start.y, w=s.cell, h=s.cell})
  end

  for _, e in ipairs(list(s, "enemy")) do
    if adam.route(e, s.points, s.kinds[e.enemy].speed) then
      adam.remove(s, e.id)
      s.lives = s.lives - 1
      adam.tone(s, 1, {wave="noise", duration=0.25, release=0.2, volume=0.4})
    end
  end

  for i = #s.shots, 1, -1 do
    s.shots[i].life = s.shots[i].life - 1
    if s.shots[i].life <= 0 then table.remove(s.shots, i) end
  end
  for _, t in ipairs(list(s, "tower")) do
    local spec = s.types[t.tower]
    local e = adam.target(t, list(s, "enemy"), spec.range, "first")
    if e and adam.ready(t, "next", s.frame, spec.every) then
      e.hp = e.hp - spec.damage
      s.shots[#s.shots+1] = {x=t.x+30, y=t.y+30, u=e.x+30, v=e.y+30, life=6}
      if e.hp <= 0 then
        s.coins = s.coins + s.kinds[e.enemy].coins
        adam.remove(s, e.id)
      end
    end
  end

  if s.lives <= 0 then s.lives, s.phase = 0, "lost"
  elseif s.waves.done and #list(s, "enemy") == 0 then
    s.phase = "won"
    adam.record(s, "vidas", s.lives)
  end
  return s
end
