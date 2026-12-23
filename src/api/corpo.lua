-- Personagem de plataforma: correr, pular, parede, dash, rampas, plataformas atravessáveis e
-- móveis, com as dez tolerâncias de maddymakesgames.com/articles/celeste_and_forgiveness.
-- Distâncias em blocos (unit pixels), velocidades em blocos por segundo e tempos em quadros.
local defaults = {
  unit=16,
  run=9, accel=6, stop=4, air_accel=9, air_stop=14, -- quadros até a velocidade e até parar
  jump=3.4, rise=21, cut=0.4, fall=16,  -- altura, quadros até o topo, corte ao soltar, queda máxima
  wall=true, slide=4, wall_push=9, wall_lock=8,
  dashes=1, dash=26, dash_time=9, dash_rest=12,
  -- tolerâncias; 0 desliga
  coyote=6,         -- 1. pular logo depois de sair da borda
  buffer=5,         -- 2. pulo pedido pouco antes de pousar
  apex=0.25,        -- 3. meia gravidade no topo, segurando o pulo (fração da velocidade do pulo)
  corner=0.3,       -- 4. desvia a cabeça de uma quina
  dash_corner=0.4,  -- 5. o dash sobe ou desce para passar da quina
  pop=0.5,          -- 6. o dash sobe na plataforma atravessável
  lift=8,           -- 7. guarda o impulso da plataforma móvel depois que ela para
  wall_reach=0.25,  -- 8. pulo na parede sem encostar
  super_reach=0.6,  -- 9. mais longe ainda, durante um dash para cima
  regret=8,         -- 10. pulou reto da parede e apertou para fora logo depois
}

-- Peças do mapa em texto. ">" desce como "\\", sem precisar de barra dobrada no JSON. legend = {["/"]={slope=1}}: cada símbolo com os campos da peça.
local pieces = {["#"]={}, ["="]={oneway=true}, ["/"]={slope=1}, ["\\"]={slope=-1}, [">"]={slope=-1}}
function adam.solids(map, size, legend)
  local list = {}
  for symbol, fields in pairs(legend or pieces) do
    if fields.slope then
      for _, m in ipairs(adam.marks(map, size, symbol)) do
        list[#list + 1] = {x=m.x, y=m.y, w=size, h=size, slope=fields.slope}
      end
    else
      for _, w in ipairs(adam.walls(map, size, symbol)) do
        for k, v in pairs(fields) do w[k] = v end
        list[#list + 1] = w
      end
    end
  end
  return list
end

-- Leva uma plataforma móvel para (x, y) e anota quanto ela andou neste passo.
function adam.carry(piece, x, y)
  piece.dx, piece.dy, piece.x, piece.y = x - piece.x, y - piece.y, x, y
  return piece
end

local function approach(v, to, by)
  if v < to then return math.min(to, v + by) end
  return math.max(to, v - by)
end
local function free(e, x, y, solids, skip)
  local box = {x=x, y=y, w=e.w, h=e.h}
  for i = 1, #solids do
    if solids[i] ~= skip and adam.overlap(box, solids[i]) then return false end
  end
  return true
end
local function sign(v) return v > 0 and 1 or v < 0 and -1 or 0 end

-- Altura da rampa debaixo do centro dos pés, a mais alta ao alcance.
local function surface(e, slopes, below, above)
  local x, feet, best = e.x + e.w/2, e.y + e.h, nil
  for i = 1, #slopes do
    local r = slopes[i]
    if x >= r.x and x <= r.x + r.w then
      local along = (x - r.x) / r.w
      local y = r.y + r.h * (r.slope > 0 and 1 - along or along)
      if feet >= y - below and feet <= y + above and (not best or y < best) then best = y end
    end
  end
  return best
end

function adam.runner(e, input, tap, walls, config)
  local c = {}
  for k, v in pairs(defaults) do c[k] = v end
  for k, v in pairs(config or {}) do
    if defaults[k] == nil then error("adam.runner: opção desconhecida: " .. k) end
    c[k] = v
  end
  local u = c.unit
  e.body = e.body or {}
  e.move = e.move or {face=1, dashes=c.dashes}
  local b, m = e.body, e.move
  b.vx, b.vy, m.did = b.vx or 0, b.vy or 0, {}

  -- Só o que está por perto.
  local solids, oneways, slopes, movers = {}, {}, {}, {}
  local mx, my = math.abs(b.vx)/60 + 2*u, math.abs(b.vy)/60 + 2*u
  for i = 1, #walls do
    local w = walls[i]
    local dx, dy = w.dx or 0, w.dy or 0
    if w.x < e.x + e.w + mx + math.abs(dx) and w.x + w.w > e.x - mx - math.abs(dx)
      and w.y < e.y + e.h + my + math.abs(dy) and w.y + w.h > e.y - my - math.abs(dy) then
      local list = w.slope and slopes or w.oneway and oneways or solids
      list[#list + 1] = w
      if dx ~= 0 or dy ~= 0 then movers[#movers + 1] = w end
    end
  end

  -- Plataformas móveis levam quem está em cima e empurram quem está no caminho.
  m.crushed = nil
  m.lift = math.max(0, (m.lift or 0) - 1)
  for i = 1, #movers do
    local w = movers[i]
    if m.ride and m.ride == w.id then
      local dx = w.dx or 0
      if free(e, e.x + dx, e.y, solids, w) then e.x = e.x + dx end
      if free(e, e.x, w.y - e.h, solids, w) then e.y = w.y - e.h else m.crushed = true end
      m.lx, m.ly, m.lift = dx*60, (w.dy or 0)*60, c.lift + 1
    elseif not w.oneway and not w.slope and adam.overlap(e, w) then
      adam.resolve(e, w)
      if not free(e, e.x, e.y, solids) then m.crushed = true end
    end
  end

  for _, key in ipairs({"coyote", "buffer", "lock", "drop", "dash", "rest", "regret"}) do
    m[key] = math.max(0, (m[key] or 0) - 1)
  end
  local dir = sign((input.right and 1 or 0) - (input.left and 1 or 0))
  if dir == 0 and math.abs(input.axisX or 0) > 0.35 then dir = sign(input.axisX) end
  local vertical = (input.down and 1 or 0) - (input.up and 1 or 0)
  if dir ~= 0 and m.lock == 0 then m.face = dir end
  if m.ground then m.coyote = c.coyote end
  if m.ground and m.dash == 0 then m.dashes = c.dashes end

  -- Correr. Quem está acima da velocidade máxima (dash, plataforma) freia devagar.
  if m.dash == 0 then
    local want = (m.lock > 0 and m.push or dir) * c.run * u
    local frames = want ~= 0 and (m.ground and c.accel or c.air_accel) or (m.ground and c.stop or c.air_stop)
    if want ~= 0 and sign(want) == sign(b.vx) and math.abs(b.vx) > math.abs(want) then frames = frames * 4 end
    b.vx = approach(b.vx, want, c.run*u / math.max(1, frames))
  end

  -- Pulo: do chão, da borda recém-deixada ou da parede.
  local speed, gravity = 120*c.jump*u/c.rise, 7200*c.jump*u/(c.rise*c.rise)
  local function leap(vx)
    b.vx, b.vy = vx, -speed
    if m.lift > 0 then b.vx, b.vy = b.vx + m.lx, b.vy + math.min(0, m.ly) end
    m.jumping, m.ground, m.ride = true, nil, nil
    m.buffer, m.coyote, m.dash, m.lift, m.did.jump = 0, 0, 0, 0, true
  end
  local function wallNear(reach)
    for _, side in ipairs({m.face, -m.face}) do
      if not free(e, e.x + side*reach, e.y, solids) then return side end
    end
  end
  if tap.action then m.buffer = c.buffer + 1 end
  if m.buffer > 0 then
    if m.ground and input.down and m.over then
      m.drop, m.buffer, m.ground, m.coyote, m.ride = 8, 0, nil, 0, nil -- desce da plataforma
    elseif m.ground or m.coyote > 0 then leap(b.vx)
    elseif c.wall then
      local rising = m.dash > 0 and (m.dy or 0) < 0
      local side = wallNear(math.max(1, (rising and c.super_reach or c.wall_reach) * u))
      if side then
        local away = dir == 0 and 0 or -side
        leap(away * c.wall_push * u)
        m.did.wall = true
        if away == 0 then m.regret, m.side = c.regret + 1, side
        else m.lock, m.push, m.face = c.wall_lock, away, away end
      end
    end
  end
  if m.regret > 0 and dir == -m.side then
    b.vx, m.regret, m.lock, m.push = -m.side * c.wall_push * u, 0, c.wall_lock, -m.side
  end

  -- Dash em oito direções, sem gravidade.
  if tap.boost and c.dashes > 0 and (m.dashes or 0) > 0 and m.rest == 0 then
    local dx, dy = dir, vertical
    if dx == 0 and dy == 0 then dx = m.face end
    m.dx, m.dy = adam.normalize(dx, dy)
    m.dash, m.rest, m.dashes = c.dash_time + 1, c.dash_time + c.dash_rest + 1, m.dashes - 1
    m.jumping, m.coyote, m.did.dash = nil, 0, true
  end
  if m.dash > 1 then b.vx, b.vy = m.dx*c.dash*u, m.dy*c.dash*u
  elseif m.dash == 1 then
    m.dash = 0
    b.vx, b.vy = m.dx*c.run*u, m.dy*c.run*u
  end
  local dashing = m.dash > 0

  -- Gravidade: menor no topo, maior se soltar cedo, limitada na parede.
  m.wall = nil
  if not dashing then
    if not input.action and m.jumping and b.vy < -speed*c.cut then b.vy = -speed*c.cut end
    local slow = input.action and m.jumping and math.abs(b.vy) < speed*c.apex
    b.vy = math.min(c.fall*u, b.vy + gravity/60 * (slow and 0.5 or 1))
    if b.vy > 0 then m.jumping = nil end
    if c.wall and not m.ground and dir ~= 0 and b.vy > 0 and not free(e, e.x + dir, e.y, solids) then
      m.wall, b.vy = dir, math.min(b.vy, c.slide*u)
    end
  end

  -- Horizontal. Perto de uma rampa a parte de baixo do corpo não conta: quem apoia é o centro.
  local before, dx, dy = m.ground, b.vx/60, b.vy/60
  local foot = 0
  for i = 1, #slopes do
    local r, feet = slopes[i], e.y + e.h
    if r.x < e.x + e.w + 1 and r.x + r.w > e.x - 1 and feet > r.y - 1 and feet < r.y + r.h + 1 then
      foot = math.max(foot, (e.w/2 + math.abs(dx)) * r.h/r.w + 1)
    end
  end
  foot = math.min(foot, e.h/2)
  if dx ~= 0 then
    local hit = adam.sweep({x=e.x, y=e.y, w=e.w, h=e.h - foot}, dx, 0, solids)
    if hit and dashing and m.dy == 0 then
      for n = 1, math.ceil(c.dash_corner*u) do
        if free(e, e.x + dx, e.y - n, solids) then e.y, hit = e.y - n, nil break end
        if free(e, e.x + dx, e.y + n, solids) then e.y, hit = e.y + n, nil break end
      end
    end
    if hit then
      local w = solids[hit.index]
      e.x, b.vx = hit.nx < 0 and w.x - e.w or w.x + w.w, 0
    else e.x = e.x + dx end
  end
  if dashing and m.dy == 0 then
    local feet = e.y + e.h
    for i = 1, #oneways do
      local w = oneways[i]
      if w.x < e.x + e.w and w.x + w.w > e.x and w.y < feet and w.y >= feet - c.pop*u
        and free(e, e.x, w.y - e.h, solids) then e.y = w.y - e.h break end
    end
  end

  -- Vertical: rampa, depois piso ou teto.
  local floor
  m.ground, m.over = nil, nil
  local slack = math.abs(dx)*2 + 2
  local ramp = #slopes > 0 and surface(e, slopes, (before and dy >= 0 and slack or 0) + math.max(0, dy), foot + slack)
  if ramp and (dy >= 0 or e.y + e.h > ramp) then
    e.y = ramp - e.h
    if dy >= 0 then floor, m.ride = true, nil end
  else
    if foot > 0 and dy >= 0 then -- passou da rampa para um bloco no mesmo nível
      for i = 1, #solids do
        local w = solids[i]
        if adam.overlap(e, w) and e.y + e.h - w.y <= foot then e.y = w.y - e.h end
      end
    end
    local list = solids
    if dy >= 0 and m.drop == 0 then
      list = table.move(solids, 1, #solids, 1, {})
      for i = 1, #oneways do
        if e.y + e.h <= oneways[i].y + 0.01 then list[#list + 1] = oneways[i] end
      end
    end
    -- No pé da rampa o piso plano está um pouco abaixo: desce até ele em vez de cair.
    local reach = before and foot > 0 and dy >= 0 and dy + slack or dy
    local hit = dy ~= 0 and adam.sweep(e, 0, reach, list)
    if hit and dy < 0 then
      for n = 1, math.ceil(c.corner*u) do
        if b.vx >= 0 and free(e, e.x + n, e.y + dy, solids) then e.x, hit = e.x + n, nil break end
        if b.vx <= 0 and free(e, e.x - n, e.y + dy, solids) then e.x, hit = e.x - n, nil break end
      end
    end
    if hit then
      local w = list[hit.index]
      if dy > 0 then
        e.y, floor, m.ride, m.over = w.y - e.h, true, w.id, w.oneway
      else e.y, m.jumping = w.y + w.h, nil end
      b.vy = 0
    else e.y = e.y + dy end
  end
  if floor then
    if not before then m.did.land = true end
    m.ground, m.jumping = true, nil
    if not dashing then b.vy = 0 end
  else m.ride = nil end
  m.state = dashing and "dash" or m.ground and (b.vx ~= 0 and "run" or "idle") or m.wall and "wall"
    or b.vy < 0 and "jump" or "fall"
  return m
end
