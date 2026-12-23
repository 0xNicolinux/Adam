"""Mundo do LDtk: três salas percorridas ida e volta, porta, retorno, mapa e blocos desenhados."""

import json
import shutil

from support import FIXTURES, Picture, adam, agent, game, write

NAMES = {"#": 1, "=": 2, "/": 3, "^": 4}


def level(name, x, y, rows, things=()):
    cells = [NAMES.get(c, 0) for row in rows for c in row]
    w, h = len(rows[0]) * 16, len(rows) * 16
    base = dict(__gridSize=16, __cWid=w // 16, __cHei=h // 16, __pxTotalOffsetX=0, __pxTotalOffsetY=0,
                __opacity=1, visible=True, autoLayerTiles=[], gridTiles=[], entityInstances=[], intGridCsv=[])
    tiles = [dict(px=[i % (w // 16) * 16, i // (w // 16) * 16], src=[0, 0], f=0, t=0, a=1)
             for i, c in enumerate(cells) if c == 1]
    objects = [dict(__identifier=kind, iid=iid, px=[px + 8, py + 16], width=16, height=16, __pivot=[.5, 1],
                    fieldInstances=[dict(__identifier=k, __type=t, __value=v) for k, t, v in fields])
               for kind, iid, px, py, fields in things]
    return dict(identifier=name, iid=name, worldX=x, worldY=y, worldDepth=0, pxWid=w, pxHei=h, __bgColor="#102030",
                fieldInstances=[], layerInstances=[
                    {**base, "__identifier": "Objetos", "layerDefUid": 2, "entityInstances": objects},
                    {**base, "__identifier": "Paredes", "layerDefUid": 1, "intGridCsv": cells,
                     "autoLayerTiles": tiles, "__tilesetRelPath": "../arte/branco.png"}])


open_, floor = "." * 20, "#" * 20
to = lambda iid: [("target", "EntityRef", {"entityIid": iid})]
WORLD = dict(jsonVersion="1.5.3", worldLayout="Free", levels=[
    level("Um", 0, 0, ["#" + "." * 19] * 10 + [floor, floor],
          [("Inicio", "a", 32, 144, [("rota", "Array<Point>", [{"cx": 1, "cy": 2}])]), ("Porta", "p1", 64, 144, to("p2"))]),
    level("Dois", 320, 0, [open_] * 10 + [floor, floor]),
    level("Tres", 640, 0, [open_] * 9 + ["." * 10 + "^" + "." * 9, floor, floor], [("Porta", "p2", 240, 144, to("p1"))]),
], defs=dict(layers=[dict(uid=1, intGridValues=[dict(value=1, identifier="solid"), dict(value=2, identifier="oneway"),
                                                dict(value=3, identifier="slope_up"), dict(value=4, identifier="espinho")]),
                     dict(uid=2, intGridValues=[])]))

RULES = """
function step(s, input)
  local mundo = adam.world("mundo")
  if not s.hero then
    local i = adam.things(mundo, "Inicio")[1]
    assert(i.fields.rota[1].x == 24 and i.fields.rota[1].y == 40)
    s.hero, s.place, s.cam, s.log = {x=i.x, y=i.y, w=12, h=16}, {}, {x=0,y=0,w=320,h=180}, {}
  end
  local tap = adam.edges(s, input)
  local room, busy = adam.visit(s.place, mundo, s.hero, s.cam)
  if s.log[#s.log] ~= room.id then s.log[#s.log+1] = room.id end
  s.walls = #room.walls
  if busy then return s end
  adam.runner(s.hero, input, tap, room.walls)
  if tap.start then adam.rest(s.place, s.hero) end
  if tap.restart then adam.back(s.place) end
  if tap.up then
    for _, p in ipairs(adam.things(mundo, "Porta", room.id)) do
      if adam.overlap(s.hero, p) then adam.travel(s.place, mundo, s.hero, p) end
    end
  end
  for _, z in ipairs(room.zones.espinho or {}) do
    if adam.overlap(s.hero, z) and not s.hurt then s.hurt = true adam.back(s.place, "entry") end
  end
  return s
end"""
DRAW = """function draw(s)
  local mundo = adam.world("mundo")
  camera(s.cam, function() adam.draw_room(mundo, s.place.room, s.cam) end)
  adam.minimap(mundo, s.place, 0, 0, 100, 40)
end"""

with game({"screen": {"w": 320, "h": 180, "pixel": True}}, RULES, DRAW) as folder:
    shutil.copy(FIXTURES / "imagens" / "branco.png", folder / "assets")
    (folder / "assets" / "mundo.ldtk").write_text(json.dumps(WORLD), encoding="utf8")
    go = lambda key, n: {"steps": n, "input": {key: True}}
    shot = folder / "a.bmp"
    start, second, spikes, back, door, one = agent(
        folder, {"steps": 2, "input": {"start": True}}, go("right", 200), go("right", 200),
        go("left", 420), go("right", 22),
        {"steps": 60, "input": {"up": True}, "shot": str(shot)})
    assert start["walls"] == 2, "blocos vizinhos viram um retângulo só"
    assert second["log"] == ["Um", "Dois"] and second["cam"]["x"] == 480
    assert spikes["hurt"] and spikes["log"][-1] == "Tres" and "lost" not in spikes["place"]
    assert back["log"] == ["Um", "Dois", "Tres", "Dois", "Um"], "ida e volta"
    assert one["place"]["room"] == "Tres" and one["hero"]["y"] == 144 and abs(one["hero"]["x"] - 882) < 1, "a porta leva ao par"
    assert one["log"][-1] == "Tres" and "trip" not in one["place"] and len(one["place"]["seen"]) == 3
    p = Picture(shot)
    assert p(50, 170) == (255, 255, 255) and p(200, 100) == (0, 0, 0), "só há bloco no chão"
    assert p(50, 20) == (255, 208, 128) and p(20, 20) == (80, 112, 160), "mapa: sala atual e a anterior"

    # Volta ao ponto de descanso, com save no meio da passagem
    save = str(folder / "s.json")
    *_, rested = agent(folder, {"steps": 2, "input": {"start": True}}, go("right", 200), go("restart", 1), {"steps": 60})
    assert rested["place"]["room"] == "Um" and rested["hero"]["x"] == rested["place"]["home"]["x"]
    middle, = agent(folder, {**go("right", 170), "until": {"log": ["Um", "Dois"]}, "save": save})
    assert middle["reached"]
    slid, = agent(folder, {"load": save, "steps": 60})
    assert slid["place"]["room"] == "Dois" and "slide" not in slid["place"]

    write(folder, rules='function step(s) adam.world("nada") return s end')
    adam(folder, "--headless", "--frames", 1, fail="nada.ldtk")
    WORLD["levels"][0]["layerInstances"] = None
    (folder / "assets" / "mundo.ldtk").write_text(json.dumps(WORLD), encoding="utf8")
    write(folder, rules='function step(s) local r = adam.world("mundo").rooms.Um return s end')
    adam(folder, "--headless", "--frames", 1, fail="Save levels separately")
