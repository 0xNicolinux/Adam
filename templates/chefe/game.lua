-- Chefe em duas fases. O herói é adam.runner, os golpes são adam.strike e os padrões do
-- chefe são adam.fight: aqui fica o que cada golpe faz.
local FEEL = {unit=40, run=6.5, jump=3.2, fall=14, wall=false}
local SLASH = {warn=4, strike=6, rest=10}
local BOOK = {
  moves = {
    investida = {warn=40, strike=38, rest=34},
    salto     = {warn=30, strike=44, rest=30},
    leque     = {warn=34, strike=8,  rest=36},
    chuva     = {warn=36, strike=60, rest=30},
  },
  phases = {
    {pick={"investida", "salto", "leque"}},
    {below=0.5, change=70, speed=1.25, pick={{"salto", "leque"}, "investida", "chuva"}},
  },
}
local FLOOR, LEFT, RIGHT = 440, 40, 920

local function start(s)
  local hero, boss = adam.find(s, "hero"), adam.find(s, "boss")
  s.walls = adam.solids(s.map, s.tile)
  s.phase, s.shots, s.slash, s.impact, s.fx = "play", {}, nil, nil, {seed=5}
  hero.x, hero.y, hero.hp, hero.max, hero.body, hero.move, hero.safe = 160, 404, 5, 5, nil, nil, nil
  boss.x, boss.y, boss.hp, boss.max, boss.act, boss.face, boss.safe = 700, 340, 24, 24, nil, -1, nil
end

local function sparks(s, x, y, color)
  adam.burst(s.fx, 14, {x=x, y=y, speed=220, variation=0.8, life=18, size=5, color=color, gravity=500})
end

local function hurtHero(s, area, attack)
  local hero = adam.find(s, "hero")
  if hero.move.dash > 0 then return end -- o dash atravessa golpes
  attack.damage, attack.push, attack.lift, attack.safe, attack.stun = 1, 330, 260, 60, 14
  if #adam.strike(attack, area, {hero}) > 0 then
    adam.impact(s, {freeze=8, shake=9})
    adam.tone(s, 110, {wave="square", duration=0.2, release=0.15, volume=0.5})
    sparks(s, hero.x + 13, hero.y + 18, 0x2f5d62)
  end
end

local function heroSlash(s, hero, boss, tap)
  local k = s.slash
  if not k then
    if tap.secondary and hero.move.dash == 0 then s.slash = {t=0, face=hero.move.face, attack={flash=5}} end
    return
  end
  k.t = k.t + 1
  if k.t > SLASH.warn and k.t <= SLASH.warn + SLASH.strike then
    local area = adam.area(hero, {x=hero.w, y=-8, w=58, h=48}, k.face)
    if #adam.strike(k.attack, area, {boss}) > 0 then
      adam.impact(s, {freeze=4, shake=4})
      adam.tone(s, 330, {wave="saw", duration=0.08, volume=0.4})
      sparks(s, area.x + area.w/2, area.y + area.h/2, 0x8a4b3c)
      hero.body.vx = -k.face * 90
    end
  elseif k.t > SLASH.warn + SLASH.strike + SLASH.rest then s.slash = nil end
end

local CLIPS = {idle="idle", run="sprint", jump="jump", fall="fall", dash="fall"}
local function dress(s, hero, did)
  if s.slash and s.slash.t == 0 then adam.animate(hero, "heroi", "attack-melee-right", {once=true, again=true, speed=2})
  elseif s.slash then adam.animate(hero, "heroi", "attack-melee-right", {once=true, speed=2})
  else adam.animate(hero, "heroi", CLIPS[hero.move.state]) end
  if did.jump then adam.squash(hero, 0.8, 1.2) elseif did.land then adam.squash(hero, 1.2, 0.8)
  elseif did.dash then adam.squash(hero, 1.25, 0.85) end
end

local function bossMove(s, boss, hero)
  local a = adam.fight(boss, BOOK, s)
  local center = hero.x + hero.w/2 - boss.x - boss.w/2
  if a.stage == "warn" and a.began then boss.face = center < 0 and -1 or 1 end
  if a.stage == "change" then
    if a.began then
      s.shots = {}
      adam.impact(s, {freeze=14, shake=14})
      adam.tone(s, 70, {wave="saw", duration=0.8, release=0.5, volume=0.5})
    end
    boss.y = math.min(FLOOR - boss.h, boss.y + 12)
  elseif a.stage == "strike" then
    if a.began then a.attack = {} end
    if a.move == "investida" then
      boss.x = adam.clamp(boss.x + boss.face * 15, LEFT, RIGHT - boss.w)
    elseif a.move == "salto" then
      if a.began then
        a.from, a.to = boss.x, adam.clamp(hero.x + hero.w/2 - boss.w/2, LEFT, RIGHT - boss.w)
      end
      local t = a.t / (a.length - 1)
      boss.x, boss.y = adam.tween(a.from, a.to, t, 1, "smooth"), FLOOR - boss.h - 240 * 4 * t * (1 - t)
      if a.t == a.length - 1 then
        adam.impact(s, {shake=10})
        adam.tone(s, 60, {wave="noise", duration=0.25, release=0.2, volume=0.5})
        for _, side in ipairs({-1, 1}) do
          adam.shoot(s.shots, {x=boss.x + boss.w/2 + side*60, y=FLOOR - 14, r=13, vx=side*330, vy=0, life=70})
        end
      end
    elseif a.move == "leque" and a.began then
      local from = {x=boss.x + boss.w/2, y=boss.y + 20}
      adam.shoot(s.shots, {x=from.x, y=from.y, r=9}, {n=a.phase == 2 and 7 or 5, spread=70, speed=300, angle=adam.aim(from, hero)})
      adam.tone(s, 420, {wave="square", duration=0.1, volume=0.3})
    elseif a.move == "chuva" and a.t % 8 == 0 then
      adam.shoot(s.shots, {x=LEFT + 30 + adam.random(s) * (RIGHT - LEFT - 60), y=-20, r=10, vx=0, vy=120, ay=420})
    end
  end
  if a.stage ~= "dead" and a.stage ~= "change" then
    a.attack = a.attack or {}
    hurtHero(s, {x=boss.x + 10, y=boss.y + 10, w=boss.w - 20, h=boss.h - 10}, a.attack)
  end
  return a
end

function step(s, input)
  local tap = adam.edges(s, input)
  if s.phase ~= "play" then
    s.ended = s.phase ~= "title" and (s.ended or 0) + 1 or nil
    if (tap.start or tap.action) and (s.ended or 60) >= 60 then s.ended = nil start(s) end
    if s.fx then adam.particles(s.fx) end
    if s.phase == "lost" then adam.animate(adam.find(s, "hero"), "heroi", "die", {once=true}) end
    return s
  end
  if adam.frozen(s) then return s end
  local hero, boss = adam.find(s, "hero"), adam.find(s, "boss")
  local free = adam.recover(hero)
  adam.recover(boss)
  local did = adam.runner(hero, free and input or {}, free and tap or {}, s.walls, FEEL).did
  if did.jump then adam.tone(s, 520, {volume=0.5}) end
  heroSlash(s, hero, boss, free and tap or {})
  dress(s, hero, did)
  local a = bossMove(s, boss, hero)
  adam.shots(s.shots, {x=LEFT, y=-60, w=RIGHT - LEFT, h=FLOOR + 60}, function(p)
    if adam.touches(p, adam.area(hero)) and (hero.safe or 0) == 0 and hero.move.dash == 0 then
      hurtHero(s, {x=p.x - p.r, y=p.y - p.r, w=2*p.r, h=2*p.r}, {})
      return true
    end
  end)
  adam.particles(s.fx)
  if hero.hp == 0 then
    s.phase = "lost"
    adam.animate(hero, "heroi", "die", {once=true})
  elseif a.stage == "dead" then
    s.phase = "won"
    adam.tone(s, 880, {duration=0.6})
  end
  return s
end
