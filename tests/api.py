"""adam.* de interface, diálogo, itens, cartas, rotas, ondas e progresso."""

import json
import sys
import tempfile
from pathlib import Path

from support import run

exe = sys.argv[1]

LUA = """
local function eq(a, b, what)
  if a ~= b then error((what or "?") .. ": " .. tostring(a) .. " ~= " .. tostring(b), 2) end
end

local function menu()
  local m = {}
  local items = {
    {id="a", x=0, y=0, w=10, h=10}, {id="off", x=0, y=20, w=10, h=10, disabled=true},
    {id="b", x=0, y=40, w=10, h=10}, {id="c", x=40, y=40, w=10, h=10},
  }
  eq(adam.menu(m, items, {}, {}), nil); eq(m.focus, "a")
  adam.menu(m, items, {down=true}, {}); eq(m.focus, "b", "pula o desabilitado")
  adam.menu(m, items, {right=true}, {}); eq(m.focus, "c")
  adam.menu(m, items, {right=true}, {}); eq(m.focus, "b", "volta")
  eq(adam.menu(m, items, {action=true}, {}), "b")
  eq(adam.menu(m, items, {click=true}, {pointerX=45, pointerY=45}), "c")
  adam.menu(m, items, {up=true}, {pointerX=45, pointerY=45}); eq(m.focus, "a", "mouse parado")
  local list = {{id="x"}, {id="y"}}
  local n = {}
  adam.menu(n, list, {up=true}); eq(n.focus, "y")
end

local function drag()
  local d = {}
  local items = {{id="card", x=0, y=0, w=10, h=10}}
  local zones = {{id="pile", x=50, y=0, w=20, h=20}}
  adam.drag(d, {click=true}, {click=true, pointerX=5, pointerY=5}, items, zones)
  adam.drag(d, {}, {click=true, pointerX=55, pointerY=8}, items, zones)
  eq(d.x, 50); eq(d.id, "card")
  local id, zone = adam.drag(d, {}, {}, items, zones)
  eq(id, "card"); eq(zone, "pile"); eq(d.id, nil)
end

local function states()
  local m = {name="menu"}
  eq(adam.transition(m, "play", 0, 10), true)
  eq(adam.transition(m, "other", 1, 10), false)
  eq(adam.update(m, 4), nil)
  eq(adam.update(m, 5), "play"); eq(adam.cover(m, 5), 1)
  adam.update(m, 10); eq(adam.cover(m, 10), 0); eq(adam.elapsed(m, 12), 7)
  adam.go(m, "end", 20); eq(m.name, "end")
end

local function talk()
  local g = {start="a", nodes={
    a={text="oi", choices={
      {text="pagar", to="b", when={coins={">=", 3}}, add={coins=-3}},
      {text="pedir", to="a", add={coins=2}},
    }},
    b={text="ok", set={done=true}},
  }}
  local d = {}
  eq(#adam.talk(g, d).choices, 1)
  adam.choose(g, d, 1); adam.choose(g, d, 1)
  eq(#adam.talk(g, d).choices, 2)
  eq(adam.choose(g, d, 1), true); eq(d.vars.done, true); eq(d.vars.coins, 1)
  eq(adam.choose(g, d), false); eq(d.ended, true)
end

local function items()
  local inv = {}
  eq(adam.give(inv, "key", 1, 1), true)
  eq(adam.give(inv, "rope", 1, 1), false)
  adam.give(inv, "key", 2); eq(adam.count(inv, "key"), 3)
  eq(adam.take(inv, "key", 5), false); eq(adam.take(inv, "key", 3), true)
  eq(#inv, 0)
end

local function cards()
  local deck, hand, discard = {1,2,3,4,5}, {}, {}
  adam.shuffle(deck, {seed=7})
  local again = adam.shuffle({1,2,3,4,5}, {seed=7})
  eq(table.concat(deck), table.concat(again))
  eq(adam.deal(deck, hand, 5, discard, {seed=1}), 5)
  adam.move(hand, discard); adam.move(hand, discard, 1)
  eq(adam.deal(deck, hand, 3, discard, {seed=1}), 2)
end

local function paths()
  local g = {{1,9,1}, {1,9,1}, {1,1,1}}
  local path, cost = adam.cheapest(g, 1,1, 3,1)
  eq(cost, 6); eq(#path, 7)
  eq(adam.cheapest({{1,0,1}}, 1,1, 3,1), nil)
  local cells = adam.reach(g, 1,1, 2)
  eq(#cells, 3); eq(cells[1].cost, 0); eq(cells[3].cost, 2)
  local e, points = {}, {{x=0,y=0}, {x=2,y=0}, {x=2,y=2}}
  eq(adam.route(e, points, 180), false); eq(e.x, 2); eq(e.y, 1)
  eq(adam.route(e, points, 180), true); eq(e.travel, 4)
end

local function combat()
  local w, list, out = {}, {{delay=1, gap=0, units={"a","b"}}, {units={"c"}}}, {}
  for i = 1, 4 do out[#out+1] = adam.waves(w, list, 0) or "-" end
  eq(table.concat(out), "-abc"); eq(w.done, true)
  local foes = {{id="far", x=8, y=0, travel=5, hp=1}, {id="near", x=1, y=0, travel=1, hp=9}}
  eq(adam.target({x=0,y=0}, foes, 20).id, "near")
  eq(adam.target({x=0,y=0}, foes, 20, "first").id, "far")
  eq(adam.target({x=0,y=0}, foes, 20, "weak").id, "far")
  eq(adam.target({x=0,y=0}, foes, 0.5), nil)
  local t = {}
  eq(adam.ready(t, "cd", 0, 10), true); eq(adam.ready(t, "cd", 9, 10), false)
  eq(adam.ready(t, "cd", 10, 10), true)
end

function step(s, input)
  menu() drag() states() talk() items() cards() paths() combat()
  -- tudo que entra no estado volta igual do JSON
  s.ui, s.bag = s.ui or {}, s.bag or {}
  adam.give(s.bag, "coin")
  s.opened = (s.persist and s.persist.opened or 0)
  if s.frame == 0 then
    s.opened = s.opened + 1
    s.persist = s.persist or {}
    s.persist.opened = s.opened
    adam.record(s, "best", 10)
    eq(adam.record(s, "best", 5), false)
  end
  return s
end
"""

with tempfile.TemporaryDirectory() as tmp:
    game = Path(tmp) / "api"
    game.mkdir()
    scene = {"frame": 0, "entities": [{"id": "a", "x": 0, "y": 0, "w": 1, "h": 1}]}
    (game / "scene.json").write_text(json.dumps(scene))
    (game / "game.lua").write_text(LUA)
    cli = [exe, "--game", game, "--restricted", "--agent"]
    states = run(cli, lines=[{"steps": 3}])
    assert states[-1]["bag"] == [{"id": "coin", "n": 3}], states
    assert states[-1]["persist"] == {"opened": 1, "best": 10}

    # o progresso sobrevive entre partidas só quando pedido
    save = Path(tmp) / "saves" / "progress.json"
    for opened in (1, 2):
        state = run([*cli, "--persist", save], lines=[{"steps": 1}])[-1]
        assert state["persist"]["opened"] == opened, state
    assert json.loads(save.read_text()) == {"opened": 2, "best": 10}
    assert run(cli, lines=[{"steps": 1}])[-1]["persist"]["opened"] == 1
    save.write_text("{quebrado")
    assert run([*cli, "--persist", save], lines=[{"steps": 1}])[-1]["persist"]["opened"] == 1
    assert save.with_name("progress.json.corrompido").exists()
