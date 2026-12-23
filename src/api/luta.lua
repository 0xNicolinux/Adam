-- Luta: áreas de golpe e de dano, impacto, padrões de ataque e projéteis em lote.
-- Tempos em quadros, velocidades em px/s.
local whole = adam.whole

-- Área relativa à entidade, espelhada quando face é -1. Sem box, é o corpo inteiro.
function adam.area(e, box, face)
  if not box then return {x=e.x, y=e.y, w=e.w, h=e.h} end
  face = face or (e.move and e.move.face) or e.face or 1
  local x = face < 0 and e.w - box.x - box.w or box.x
  return {x=e.x + x, y=e.y + box.y, w=box.w, h=box.h}
end

-- Golpe: attack = {damage=, push=, lift=, safe=, stun=} vale para cada alvo uma vez, até
-- attack.done ser apagado. Alvos têm hp e, se quiser, hurt (área que leva dano).
-- Devolve a lista de quem foi atingido agora.
function adam.strike(attack, area, targets, face)
  local struck = {}
  attack.done = attack.done or {}
  for i = 1, #targets do
    local t = targets[i]
    if (t.hp or 0) > 0 and (t.safe or 0) == 0 and not attack.done[t.id]
      and adam.overlap(area, adam.area(t, t.hurt)) then
      attack.done[t.id] = true
      t.hp = math.max(0, t.hp - (attack.damage or 1))
      t.safe, t.stun, t.flash = attack.safe or 0, attack.stun or 0, attack.flash or 6
      if attack.push or attack.lift then
        local side = face or (t.x + t.w/2 < area.x + area.w/2 and -1 or 1)
        t.body = t.body or {}
        t.body.vx = side * (attack.push or 0)
        t.body.vy = -(attack.lift or 0)
      end
      struck[#struck + 1] = t
    end
  end
  return struck
end

-- Conta safe (invencível), stun (sem controle) e flash (piscando). Chame uma vez por passo.
function adam.recover(e)
  for _, key in ipairs({"safe", "stun", "flash"}) do
    if e[key] then e[key] = e[key] > 1 and e[key] - 1 or nil end
  end
  return e.stun == nil
end

-- Impacto: para o jogo por freeze quadros e treme a tela. O maior pedido vale.
function adam.impact(s, options)
  local i = s.impact or {freeze=0, shake=0}
  i.freeze = math.max(i.freeze, whole(options.freeze or 0, 0, "freeze"))
  i.shake = math.max(i.shake, options.shake or 0)
  s.impact = i
end
-- No começo do step: `if adam.frozen(s) then return s end`.
function adam.frozen(s)
  local i = s.impact
  if not i then return false end
  i.shake = i.shake * 0.88
  if i.shake < 0.3 then i.shake = 0 end
  if i.freeze > 0 then i.freeze = i.freeze - 1 return true end
  if i.shake == 0 then s.impact = nil end
  return false
end
-- Deslocamento do tremor em pixels inteiros, para não abrir emendas no cenário. scale de 0 a 1 respeita quem prefere menos.
function adam.shake(s, scale)
  if adam.settings(s).shake == false then return 0, 0 end
  local reach = (s.impact and s.impact.shake or 0) * (scale or 1)
  if reach == 0 then return 0, 0 end
  local f = s.frame
  return math.floor(reach * math.sin(f * 2.4) + 0.5), math.floor(reach * math.sin(f * 3.1 + 1) + 0.5)
end

-- Padrões de um chefe. book = {
--   moves  = {investida={warn=30, strike=20, rest=25}, ...},
--   phases = {{pick={"investida", {"salto", "tiro"}}}, {below=0.5, change=60, speed=1.3, pick={...}}},
-- }
-- Um item de pick pode ser uma sequência. Nunca sorteia o mesmo item duas vezes seguidas, se
-- houver outro. e precisa de hp e max. Devolve e.act = {move=, stage=, t=, length=, phase=, began=}:
-- stage é warn, strike, rest, change (troca de fase) ou dead; began vale no primeiro quadro.
function adam.fight(e, book, stream)
  local a = e.act or {phase=1, queue={}}
  e.act = a
  local function enter(stage, length)
    a.stage, a.t, a.length, a.began = stage, 0, math.max(1, math.floor(length + 0.5)), true
  end
  local function choose()
    if #a.queue == 0 then
      local pick, options = book.phases[a.phase].pick, {}
      for i = 1, #pick do
        if #pick == 1 or i ~= a.last then options[#options + 1] = i end
      end
      a.last = options[math.floor(adam.random(stream) * #options) + 1]
      local item = pick[a.last]
      a.queue = type(item) == "table" and table.move(item, 1, #item, 1, {}) or {item}
    end
    a.move = table.remove(a.queue, 1)
    if not book.moves[a.move] then error("adam.fight: golpe desconhecido: " .. tostring(a.move)) end
  end
  local function pace(stage)
    return (book.moves[a.move][stage] or 0) / (book.phases[a.phase].speed or 1)
  end
  a.began = nil
  if e.hp <= 0 then
    if a.stage ~= "dead" then enter("dead", 1) else a.t = a.t + 1 end
    return a
  end
  local after = book.phases[a.phase + 1]
  if after and e.hp / e.max <= after.below then
    a.phase, a.queue, a.last, a.move = a.phase + 1, {}, nil, nil
    enter("change", after.change or 1)
    return a
  end
  if a.stage then
    a.t = a.t + 1
    if a.t < a.length then return a end
  end
  -- Etapas sem duração são puladas.
  if a.stage == "warn" then enter("strike", pace("strike"))
  elseif a.stage == "strike" and pace("rest") > 0 then enter("rest", pace("rest"))
  else
    choose()
    if pace("warn") > 0 then enter("warn", pace("warn")) else enter("strike", pace("strike")) end
  end
  return a
end

-- Projéteis: listas simples, fora de s.entities, para caber em quantidade.
-- shot = {x=, y=, r=, vx=, vy=, ax=, ay=, life=, spin=}; x e y são o centro.
function adam.shoot(list, shot, options)
  local o = options or {}
  local n = whole(o.n or 1, 1, "n")
  local spread, first = o.spread or 0, o.angle or 0
  local step = n > 1 and (spread >= 360 and 360/n or spread/(n - 1)) or 0
  if spread < 360 then first = first - (n > 1 and spread/2 or 0) end
  for i = 0, n - 1 do
    local new = {}
    for k, v in pairs(shot) do new[k] = v end
    if o.speed then
      local rad = math.rad(first + step*i)
      new.vx, new.vy = o.speed * math.cos(rad), o.speed * math.sin(rad)
    end
    new.r, new.life = new.r or 4, new.life or 300
    list[#list + 1] = new
  end
  return n
end
-- Ângulo em graus de a para o centro de b.
function adam.aim(a, b)
  return math.deg(math.atan(b.y + (b.h or 0)/2 - a.y - (a.h or 0)/2, b.x + (b.w or 0)/2 - a.x - (a.w or 0)/2))
end
-- Avança todos. Some quem acaba a vida ou sai de bounds, e quem faz fn(shot) devolver true.
function adam.shots(list, bounds, fn)
  local kept = 0
  for i = 1, #list do
    local p = list[i]
    p.vx, p.vy = p.vx + (p.ax or 0)/60, p.vy + (p.ay or 0)/60
    p.x, p.y, p.life = p.x + p.vx/60, p.y + p.vy/60, p.life - 1
    local out = bounds and (p.x + p.r < bounds.x or p.x - p.r > bounds.x + bounds.w
      or p.y + p.r < bounds.y or p.y - p.r > bounds.y + bounds.h)
    if p.life > 0 and not out and not (fn and fn(p)) then
      kept = kept + 1
      list[kept] = p
    end
  end
  for i = #list, kept + 1, -1 do list[i] = nil end
  return kept
end
-- Disco de um projétil contra um retângulo.
function adam.touches(p, r)
  local dx = p.x - adam.clamp(p.x, r.x, r.x + r.w)
  local dy = p.y - adam.clamp(p.y, r.y, r.y + r.h)
  return dx*dx + dy*dy < p.r*p.r
end
