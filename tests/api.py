"""A biblioteca adam.* inteira, com as contas feitas dentro do próprio Lua."""


from support import agent, game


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
  local path, cost = adam.path(g, 1,1, 3,1)
  eq(cost, 6); eq(#path, 7)
  eq(adam.path({{1,0,1}}, 1,1, 3,1), nil)
  eq(#adam.path(adam.grid({"..", "#."}), 1,1, 2,2), 3)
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

local function sweeps()
  -- encostar na quina, deslizar e bater de novo não pode atravessar
  local floor, wall = {id="floor",x=-50,y=10,w=100,h=1}, {id="wall",x=5,y=-10,w=1,h=40}
  local e = {x=0, y=2, w=1, h=1, body={vx=20, vy=15}}
  local hits = adam.slide(e, 20, 15, {floor, wall})
  eq(hits[1].id, "wall"); eq(hits[2].id, "floor"); eq(e.x, 4); eq(e.y, 9)
  eq(e.body.vx, 0); eq(e.body.vy, 0)
  eq(adam.raycast(0, 10, 20, 0, {floor}), nil, "raio na borda")
  eq(adam.sweep({x=8,y=8,w=1,h=1}, -4, 0, {wall}).t, 0.5)
  eq(adam.sweep({x=0,y=0,w=1,h=1}, 120, 0, {{x=60,y=0,w=2,h=9}, {id="thin",x=5,y=0,w=0.1,h=9}}).id, "thin")
  local walls = adam.walls({"##.", "..#"}, 10)
  eq(#walls, 2); eq(walls[1].w, 20); eq(adam.marks({"..o"}, 10, "o")[1].x, 20)
end

local function camera()
  local cam = {x=2, y=1, zoom=2, w=800, h=600}
  local x, y = adam.project(cam, 5, 2)
  eq(x, 406); eq(y, 302)
  local wx, wy = adam.unproject(cam, x, y)
  eq(wx, 5); eq(wy, 2)
  adam.follow(cam, 1000, 1500, 1, {x=0, y=0, w=1200, h=800}); eq(cam.x, 1000); eq(cam.y, 650)
  adam.follow(cam, -20, 90, 0.8, {x=-50, y=-30, w=100, h=80}); eq(cam.x, 0); eq(cam.y, 10)
end

local function effects()
  local clip = {frames={"a","b","c"}, ticks=2, loop=false}
  eq(adam.animation(clip, 2), "b"); eq(select(3, adam.animation(clip, 6)), true)
  eq(adam.tween(4, 16, 2, 4, "smooth"), 10); eq(adam.tween(0, 1, 9, 4, "bounce"), 1)
  local fx = {seed=3, capacity=2}
  eq(adam.burst(fx, 30, {life=2}), 2); eq(adam.burst(fx, 1), 0)
  eq(adam.particles(fx), 2); eq(adam.particles(fx), 0); eq(fx.particles, nil)
  local seen = ""
  local s = {entities={{id="a", v=1}, {id="b", v=1}}}
  adam.each(s, "v", function(e) seen = seen .. e.id adam.remove(s, e.id) end)
  eq(seen, "ab", "remover durante o percurso"); eq(#s.entities, 0)
end

local function timers(s)
  if s.frame == 0 then
    adam.emit(s, "pronto")
    adam.schedule(s, "pulso", 1, "pulso", nil, 2)
    adam.schedule(s, "porta", 4, "velho")
    adam.schedule(s, "porta", 1, "porta")
  end
  local names = {}
  for i, e in ipairs(adam.poll(s)) do names[i] = e.name end
  s.nomes = table.concat(names, " ")
  if s.frame == 4 then eq(adam.cancel(s, "pulso"), true) end
end

function step(s, input)
  menu() drag() states() talk() items() cards() paths() combat() sweeps() camera() effects()
  timers(s)
  s.bag = s.bag or {}
  adam.give(s.bag, "coin")
  return s
end
"""

with game({}, LUA) as folder:
    states = agent(folder, *[{"steps": 1}] * 7)
    assert [s["nomes"] for s in states] == ["pronto", "pulso porta", "", "pulso", "", "", ""], [s["nomes"] for s in states]
    assert states[-1]["bag"] == [{"id": "coin", "n": 7}]  # o que entra no estado volta igual
