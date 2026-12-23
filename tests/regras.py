"""Isolamento, determinismo e mensagens de erro de game.lua."""

from support import adam, agent, game, write

ONE = {"entities": [{"id": "a", "x": 0, "y": 0, "w": 1, "h": 1}]}


def body(code):
    return f"function step(s, input)\n {code}\n return s end"


def fails(folder, message, **files):
    write(folder, **files)
    adam(folder, "--headless", "--frames", 2, fail=message)


with game(ONE) as folder:
    for code, message in [
        ("while true do end", "limite de instruções"),
        ("os.execute('exit')", "os"), ("io.open('x')", "io"), ("dofile('x')", "dofile"),
        ("load('return 1')()", "load"), ("math.random()", "random"), ("pcall(print)", "pcall"),
        ("local x = nil; x.y = 1", "caso/game.lua:2:"),
        ('adam.schedule(s, "x", -1, "y")', "em caso/game.lua:2:"),
        ("s.v = {0/0}", "s.v[1]"), ("s.me = s", "referência circular"), ("s.f = step", "s.f"),
        ("s.m = {1, 2, k=3}", "s.m"), ("s.m = {[5]=1, [9]=2}", "s.m"),
        ("s.big = {} for k = 1, 300000 do s.big[k] = k end", "200 mil"),
        ('s.x = string.rep("a", 2e9)', "not enough memory"),
        ('s.x = ("é"):sub(1, 1)', "UTF-8"),
        ("s.entities[2] = {id='a'}", "id repetido"), ("s.entities[1].w = 'x'", "w precisa ser um número"),
        ('adam.play(s, "moeda")', "som não encontrado"), ('adam.tone(s, 0)', "frequency"),
        ('adam.tone(s, 100, {wave="nada"})', "onda desconhecida"),
        ("next(s, 'x')", "use pairs"), ("for k in pairs({[s]=1}) do end", "pairs só aceita"),
    ]:
        fails(folder, message, rules=body(code))
    fails(folder, "faltou `return s`", rules="function step(s) end")
    fails(folder, "function step", rules="x = 1")
    fails(folder, "caso/game.lua:2:", rules="function step(s)\n x = = 1\nend")
    (folder / "game.lua").write_bytes(b"\x1bLua")
    adam(folder, "--headless", fail="binary")
    (folder / "game.lua").unlink()
    adam(folder, "--headless", fail="game.lua")

    # uma falha não estraga o estado: o agente vê o quadro anterior e pode seguir
    write(folder, rules=body("s.n = (s.n or 0) + 1 if input.erro then error('ops') end"))
    good, bad, after = agent(folder, {"steps": 2}, {"steps": 1, "input": {"erro": True}}, {"steps": 1}, code=1)
    assert good["n"] == 2 and "ops" in bad["error"] and bad["frame"] == 2 and after["n"] == 3

    # módulos ao lado de game.lua
    (folder / "util.lua").write_text("return {dobro=function(x) return 2*x end}")
    write(folder, rules='local u = require("util")\n' + body('assert(u == require("util")) s.n = u.dobro(4)'))
    assert agent(folder, {"steps": 1})[0]["n"] == 8
    (folder / "volta.lua").write_text('return require("volta")')
    for name, message in [("../fora", "sem pasta"), ("volta", "em círculo"), ("nada", "nada.lua")]:
        fails(folder, message, rules=f'require("{name}")')

    # cena
    write(folder, rules=body(""))
    for scene, message in [
        ('{"entities": [}', "scene.json: parse error at line 1"), ("[1]", "objeto JSON"),
        ({"entities": [{"x": 1}]}, "id em texto"), ({"frame": 1.5}, "s.frame"),
        ({"bindings": {"mapa": 3}}, "bindings.mapa"), ({"bindings": {"mapa": "Nada"}}, "tecla desconhecida"),
        ({"screen": {"w": 5}}, "screen.w"),
    ]:
        fails(folder, message, scene=scene)

# A ordem de pairs, de table.sort e a separação entre inteiro e decimal não mudam entre
# execuções nem depois de um save. No Lua comum as duas primeiras são sorteadas.
with game({}, """
function step(s, input)
  if s.frame == 0 then
    s.t = {}
    for i = 1, 60 do s.t["k" .. (i * 37 % 61)] = i end
  end
  local list = {}
  for k in pairs(s.t) do list[#list+1] = k end
  s.ordem = table.concat(list, " ")
  local many = {}
  for i = 1, 500 do many[i] = {i=i, v=i % 7} end
  table.sort(many, function(a, b) return a.v < b.v end)
  local ids = {}
  for i, m in ipairs(many) do ids[i] = m.i end
  s.ordenado = table.concat(ids, " ")
  local mixed = {}
  for k in pairs({10, 20, b=1, a=2}) do mixed[#mixed+1] = tostring(k) end
  s.misto = table.concat(mixed, " ")
  s.tipos = math.type(s.inteiro or 3) .. " " .. math.type(s.decimal or 3.0)
  s.inteiro, s.decimal = 3, 3.0
  return s
end""") as folder:
    save = folder.parent / "s.json"
    runs = [agent(folder, {"steps": 1, "save": str(save)}, {"steps": 1}) for _ in range(4)]
    assert all(r == runs[0] for r in runs)
    assert agent(folder, {"load": str(save), "steps": 1})[0] == runs[0][1]
    first = runs[0][1]
    assert first["ordem"].split() == sorted(first["ordem"].split()) and len(first["ordem"].split()) == 60
    assert first["misto"] == "1 2 a b" and first["tipos"] == "integer float"
