"""Combate: golpes, impacto, padrões do chefe, projéteis e o clarão nas imagens."""

import shutil

from support import FIXTURES, agent, game, picture

LUA = """
local function eq(a, b, what)
  if a ~= b then error((what or "?") .. ": " .. tostring(a) .. " ~= " .. tostring(b), 2) end
end
local function golpes()
  local e = {id="a", x=100, y=0, w=20, h=20, face=1}
  eq(adam.area(e, {x=20, y=5, w=30, h=10}).x, 120)
  eq(adam.area(e, {x=20, y=5, w=30, h=10}, -1).x, 70, "espelha")
  local t = {id="b", x=130, y=0, w=20, h=20, hp=3}
  local attack, area = {damage=2, push=100, lift=50, safe=10, stun=3}, adam.area(e, {x=20, y=0, w=30, h=20})
  eq(#adam.strike(attack, area, {t}), 1); eq(t.hp, 1); eq(t.body.vx, 100); eq(t.body.vy, -50)
  eq(#adam.strike(attack, area, {t}), 0, "um golpe acerta uma vez")
  eq(#adam.strike({}, area, {t}), 0, "invencível")
  eq(adam.recover(t), false); adam.recover(t); eq(adam.recover(t), true, "fim do atordoamento")
  for _ = 1, 7 do adam.recover(t) end
  eq(t.safe, nil); eq(#adam.strike({damage=9}, area, {t}), 1); eq(t.hp, 0)
  eq(#adam.strike({}, area, {t}), 0, "morto não apanha")
  t.hp, t.hurt = 5, {x=0, y=100, w=20, h=20}
  eq(#adam.strike({}, area, {t}), 0, "a área de dano manda")
end
local function impacto()
  local s = {frame=3}
  adam.impact(s, {freeze=3, shake=5}); adam.impact(s, {freeze=1, shake=9})
  local n = 0
  while adam.frozen(s) do n = n + 1 end
  eq(n, 3); assert(adam.shake(s) ~= 0); eq(adam.shake(s, 0), 0)
  for _ = 1, 60 do adam.frozen(s) end
  eq(s.impact, nil, "o tremor acaba")
end
local function padroes()
  local book = {moves={a={warn=4, strike=2, rest=2}, b={strike=3}, c={warn=2, strike=2}},
    phases={{pick={"a", {"b", "c"}}}, {below=0.5, change=5, speed=2, pick={"a"}}}}
  local boss, luck, seen, last = {hp=10, max=10}, {seed=9}, {}, nil
  for _ = 1, 400 do
    local act = adam.fight(boss, book, luck)
    if act.began and act.stage == "strike" then seen[#seen + 1] = act.move end
  end
  for i = 2, #seen do
    assert(not (seen[i] == "a" and seen[i-1] == "a"), "repetiu")
    if seen[i-1] == "b" then eq(seen[i], "c", "sequência") end
  end
  boss.hp = 5
  eq(adam.fight(boss, book, luck).stage, "change"); eq(boss.act.phase, 2)
  for _ = 1, 5 do adam.fight(boss, book, luck) end
  eq(boss.act.stage, "warn"); eq(boss.act.length, 2, "a segunda fase é mais rápida")
  boss.hp = 0
  eq(adam.fight(boss, book, luck).stage, "dead")
end
local function tiros()
  local list = {}
  eq(adam.shoot(list, {x=0, y=0}, {n=4, spread=360, speed=60}), 4)
  assert(math.abs(list[1].vx - 60) < 1e-9 and math.abs(list[2].vy - 60) < 1e-9)
  list = {}
  adam.shoot(list, {x=0, y=0, r=5}, {n=3, spread=90, speed=60, angle=0})
  assert(math.abs(list[2].vy) < 1e-9 and math.abs(list[1].vy + list[3].vy) < 1e-9, "leque centrado")
  for _ = 1, 60 do adam.shots(list) end
  assert(math.abs(list[2].x - 60) < 1e-6)
  eq(adam.shots(list, {x=0, y=-20, w=100, h=40}), 1, "fora dos limites")
  eq(adam.shots(list, nil, function() return true end), 0)
  eq(adam.aim({x=0, y=0}, {x=0, y=10}), 90)
  eq(adam.touches({x=0, y=0, r=5}, {x=4, y=4, w=9, h=9}), false, "a quina do disco é redonda")
  eq(adam.touches({x=0, y=0, r=6}, {x=4, y=4, w=9, h=9}), true)
end
function step(s)
  if s.frame == 0 then golpes() impacto() padroes() tiros() end
  s.shots = s.shots or {}
  if s.muitos and #s.shots == 0 then
    adam.shoot(s.shots, {x=480, y=270, life=100000}, {n=1000, spread=360, speed=50})
  end
  adam.shots(s.shots, nil, function(p) return adam.touches(p, {x=0, y=0, w=1, h=1}) end)
  return s
end
"""

with game({"seed": 1, "muitos": True}, LUA, "function draw(s) end") as folder:
    agent(folder, {"steps": 1})
    cost = agent(folder, {"steps": 60, "profile": True})[0]["profile"]["rules_ms"]
    print(f"1.000 projéteis: {cost:.2f} ms de regras por passo")
    assert cost < 16, cost

# clarão: cobre a imagem com a cor, só onde ela existe
with game() as folder:
    shutil.copytree(FIXTURES / "imagens", folder / "assets", dirs_exist_ok=True)
    p = picture(folder, """function draw(s) box(0,0,960,540,0x000000)
      image("dupla",0,0,200,100,{filter="nearest",flash=1}) image("dupla",300,0,200,100,{filter="nearest",flash=1,flash_color=0xff0000})
      image("dupla",0,200,200,100,{filter="nearest",flash=.5}) image("meio",300,200,100,100,{flash=1}) end""")
    assert p(50, 50) == p(150, 50) == (255, 255, 255) and p(350, 50) == (255, 0, 0) and p(550, 50) == (0, 0, 0)
    p.near(150, 250, (128, 255, 128))
    p.near(350, 250, (128, 128, 128), 3)
