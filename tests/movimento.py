"""Personagem de plataforma: cada tolerância salva a partida ligada e a perde desligada."""

from support import agent, game

RULES = """
local maps = {
  chao   = {"..........", "..........", "..........", "..........", "##########"},
  borda  = {"................", "................", "................", "................", "####......######"},
  teto   = {"..........", "..........", "....####..", "..........", "..........", "##########"},
  degrau = {"..........", "..........", "..........", "....######", "##########"},
  passar = {"..........", "..........", "..===.....", "..........", "##########"},
  parede = {"......#", "......#", "......#", "......#", "......#", "......#", "......#", "#######"},
  rampa  = {"..............", "..............", "....../##\\\\....", "...../####\\\\...", "##############"},
}
function step(s, input)
  if s.frame == 0 then
    s.map = maps[s.sala]
    s.walls = adam.solids(s.map, 16)
    s.entities = {{id="eu", x=s.x, y=s.y, w=10, h=14}}
    if s.movel then
      s.walls[#s.walls + 1] = {id="balsa", x=s.movel.x, y=s.movel.y, w=48, h=8, oneway=s.movel.oneway}
    end
    s.alto, s.longe, s.feitos = s.y, s.x, {}
  end
  local eu, tap = s.entities[1], adam.edges(s, input)
  if s.movel then
    local balsa = s.walls[#s.walls]
    local go = s.frame < s.movel.ate and 1 or 0
    adam.carry(balsa, balsa.x + s.movel.vx*go, balsa.y + s.movel.vy*go)
  end
  local m = adam.runner(eu, input, tap, s.walls, s.config)
  s.alto, s.longe = math.min(s.alto, eu.y), math.max(s.longe, eu.x)
  for k in pairs(m.did) do s.feitos[k] = (s.feitos[k] or 0) + 1 end
  s.menor = math.min(s.menor or eu.x, eu.x)
  return s
end
"""


def play(sala, x, y, tape, config=None, **more):
    """tape: "20 right, 1 right action" → estado final."""
    lines = []
    for part in tape.split(","):
        steps, *keys = part.split()
        lines.append({"steps": int(steps), "input": {k: True for k in keys}})
    with game({"sala": sala, "x": x, "y": y, "config": config or {}, **more}, RULES) as folder:
        return agent(folder, *lines)[-1]


def me(s):
    return s["entities"][0]


def tolerance(name, good, *args, off=0, **options):
    on, without = play(*args, **options), play(*args, config={**options.pop("config", {}), name: off}, **options)
    assert good(on), (name, "ligada", me(on), on["feitos"])
    assert not good(without), (name, "desligada", me(without), without["feitos"])


jumped = lambda s: s["feitos"].get("jump", 0)
tolerance("coyote", jumped, "borda", 40, 50, "9 right, 8 right, 1 right action, 20 right")
tolerance("buffer", jumped, "chao", 20, 20, "15, 1 action, 25 action", config={"wall": False})
top = play("chao", 20, 50, "5, 45 action")
assert 40 < 50 - top["alto"] < 75, "o pulo sobe perto de 3,4 blocos"
tolerance("apex", lambda s: not me(s)["move"].get("ground"), "chao", 20, 50, "5, 44 action")
tolerance("corner", lambda s: s["alto"] < 32, "teto", 57, 66, "5, 25 action")
tolerance("dash_corner", lambda s: s["longe"] > 80, "degrau", 20, 38, "1 right boost, 15 right")
tolerance("pop", lambda s: me(s)["y"] == 18, "passar", 5, 23, "1 right boost, 6 right")
# a balsa anda 2 px por quadro, para no quadro 30, e o pulo vem 5 quadros depois
raft = dict(movel={"x": 20, "y": 40, "vx": 2, "vy": 0, "ate": 30, "oneway": True})
assert me(play("chao", 40, 26, "30", **raft))["x"] == 98, "a balsa leva quem está em cima"
tolerance("lift", lambda s: me(s)["body"]["vx"] > 60, "chao", 40, 26, "35, 1 action, 3 action", **raft)
tolerance("wall_reach", jumped, "parede", 83, 20, "5, 1 action, 5 action", off=0)
tolerance("super_reach", jumped, "parede", 78, 60, "1 up boost, 3 up, 1 up action, 3 up action", off=0.25)
tolerance("regret", lambda s: me(s)["x"] < 70, "parede", 86, 30, "3, 1 action, 4 action, 12 action left",
          config={"air_accel": 200})

# o resto do movimento
tap, held = play("chao", 20, 50, "5, 1 action, 40"), play("chao", 20, 50, "5, 41 action")
assert tap["alto"] > held["alto"] + 15, "soltar cedo encurta o pulo"
walked = play("chao", 5, 50, "20 right, 20")
assert walked["feitos"] == {"land": 1} and me(walked)["body"]["vx"] == 0 and me(walked)["move"]["state"] == "idle"
slid = me(play("parede", 80, 0, "40 right"))
assert slid["move"]["state"] == "wall" and slid["body"]["vy"] == 64
twice = play("chao", 5, 20, "1 right boost, 12 right, 1, 1 left boost, 5")
assert twice["feitos"]["dash"] == 1, "um dash por salto"
down = play("passar", 45, 18, "5, 1 down action, 20")
assert me(play("passar", 45, 18, "20"))["y"] == 18 and me(down)["y"] == 50, "desce da plataforma"
up = play("passar", 45, 50, "5, 45 action")
assert me(up)["y"] == 18, "sobe por baixo"
elevator = dict(movel={"x": 20, "y": 60, "vx": 0, "vy": -1, "ate": 40})
assert me(play("chao", 30, 46, "40", **elevator))["y"] == 6
pushed = play("chao", 60, 50, "20", movel={"x": 0, "y": 45, "vx": 2, "vy": 0, "ate": 20})
assert me(pushed)["x"] == 88, "a balsa empurra"

# rampa: sobe, passa por cima e desce sem sair do chão nem travar
with game({"sala": "rampa", "x": 40, "y": 50, "config": {}}, RULES) as folder:
    rows = agent(folder, {"steps": 2}, *[{"steps": 1, "input": {"right": True}}] * 72)
    path = [me(r) for r in rows[1:]]
    assert all(p["move"].get("ground") for p in path), next(p for p in path if not p["move"].get("ground"))
    assert min(p["y"] for p in path) == 18 and path[-1]["y"] == 50 and path[-1]["x"] > 200
    assert max(abs(a["y"] - b["y"]) for a, b in zip(path, path[1:])) < 3.5
    back = agent(folder, {"steps": 2}, {"steps": 72, "input": {"right": True}}, {"steps": 78, "input": {"left": True}})
    assert me(back[-1])["x"] < 50 and back[-1]["feitos"].get("land") == 1, back[-1]["feitos"]
