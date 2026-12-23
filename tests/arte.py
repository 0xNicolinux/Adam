"""Folhas do Aseprite: leitura, animação, fatias, eventos, desenho e o conversor sem Aseprite."""

import json
import struct
import subprocess
import sys
import zlib

from support import ROOT, adam, agent, game, picture


def ase(path):
    """Um .aseprite de 4×2 com três quadros: camada oculta, cel ligado, etiquetas, fatia e evento."""
    def text(s):
        return struct.pack("<H", len(s.encode())) + s.encode()

    def chunk(kind, body):
        return struct.pack("<IH", len(body) + 6, kind) + body

    def layer(name, flags):
        return chunk(0x2004, struct.pack("<HHHHHHB3x", flags, 0, 0, 0, 0, 0, 255) + text(name))

    def cel(n, x, y, w, h, color):
        return chunk(0x2005, struct.pack("<HhhBHh5xHH", n, x, y, 255, 2, 0, w, h) + zlib.compress(bytes(color) * w * h))

    def user(s):
        return chunk(0x2020, struct.pack("<I", 1) + text(s))

    tags = struct.pack("<H8x", 2) + struct.pack("<HHBH10x", 0, 1, 0, 0) + text("anda") + struct.pack("<HHBH10x", 2, 2, 0, 1) + text("freia")
    cut = struct.pack("<III", 2, 2, 0) + text("golpe") + struct.pack("<IiiIIii", 1, 2, 0, 2, 2, 0, 0) + struct.pack("<IiiIIii", 2, 0, 0, 0, 0, 0, 0)
    frames = [
        (50, [layer("corpo", 1), layer("rascunho", 0), chunk(0x2018, tags), chunk(0x2022, cut),
              cel(0, 0, 0, 2, 2, (255, 0, 0, 255)), cel(1, 0, 0, 4, 2, (9, 9, 9, 255))]),
        (100, [cel(0, 2, 0, 2, 2, (0, 255, 0, 255)), user("passo")]),
        (100, [chunk(0x2005, struct.pack("<HhhBHh5xH", 0, 0, 0, 255, 1, 0, 0))]),
    ]
    body = b""
    for ms, chunks in frames:
        data = b"".join(chunks)
        body += struct.pack("<IHHH2xI", len(data) + 16, 0xF1FA, len(chunks), ms, len(chunks)) + data
    head = struct.pack("<IHHHHHI", len(body) + 128, 0xA5E0, len(frames), 4, 2, 32, 1)
    path.write_bytes(head.ljust(128, b"\0") + body)


RULES = """
local links = {["anda>freia"]="freia"}
function step(s, input)
  local e = s.entities[1]
  local r = adam.animate(e, "heroi", input.nome or "anda", {links={["freia>anda"]="freia"}, again=input.de_novo})
  s.quadro, s.evento, s.fim, s.area = r.frame, r.event, r.done, adam.slice(e, "golpe")
  if input.estica then adam.squash(e, 2, 0.5) end
  return s
end"""
HERO = {"id": "eu", "x": 10, "y": 10, "w": 4, "h": 2, "face": 1}

with game({"entities": [HERO]}, RULES) as folder:
    source = folder.parent / "heroi.aseprite"
    ase(source)
    done = subprocess.run([sys.executable, "tools/aseprite.py", source, folder / "assets" / "heroi"], cwd=ROOT,
                          capture_output=True, encoding="utf8")
    assert done.returncode == 0 and json.loads(done.stdout)["clips"] == ["anda", "freia"], done
    rows = agent(folder, *[{"steps": 1}] * 10)
    assert [r["quadro"] for r in rows] == [1, 1, 1, 2, 2, 2, 2, 2, 2, 1], "50 ms são 3 quadros; 100 ms, 6"
    assert [r.get("evento") for r in rows[:5]] == [None, None, None, "passo", None], "o evento vem uma vez"
    assert rows[0].get("area") is None and rows[3]["area"] == {"x": 2, "y": 0, "w": 2, "h": 2}, rows[3]
    stop = agent(folder, {"steps": 1}, {"steps": 9, "input": {"nome": "freia"}})[-1]
    assert stop["quadro"] == 3 and stop["fim"] and stop["entities"][0]["anim"]["clip"] == "freia"
    back = agent(folder, {"steps": 8, "input": {"nome": "freia"}}, {"steps": 1}, {"steps": 5}, {"steps": 1})
    assert [b["quadro"] for b in back[1:]] == [3, 3, 1], "a passagem toca uma vez antes"
    wide = agent(folder, {"steps": 1, "input": {"estica": True}}, {"steps": 1}, {"steps": 60})
    assert wide[0]["entities"][0]["anim"]["sx"] == 2 and 1.7 < wide[1]["entities"][0]["anim"]["sx"] < 1.9
    assert wide[2]["entities"][0]["anim"]["sx"] == 1

    # desenho: pivô nos pés, espelho e esticão
    draw = 'function draw(s) box(0,0,960,540,0x000000) adam.sprite(s.entities[1], {scale=10, filter="nearest"}) end'
    (folder / "draw.lua").write_text(draw)
    shot = folder / "a.bmp"
    from support import Picture
    # pés em (12, 12): o quadro 40×20 vai de x = -8 a 32 e de y = -8 a 12
    agent(folder, {"steps": 1, "shot": str(shot)})
    p = Picture(shot)
    assert p(5, 5) == (255, 0, 0) and p(20, 5) == (0, 0, 0) and p(5, 14) == (0, 0, 0)
    agent(folder, {"steps": 4, "shot": str(shot)})
    assert Picture(shot)(20, 5) == (0, 255, 0) and Picture(shot)(5, 5) == (0, 0, 0)
    (folder / "scene.json").write_text(json.dumps({"entities": [{**HERO, "face": -1}]}))
    agent(folder, {"steps": 1, "shot": str(shot)})
    assert Picture(shot)(20, 5) == (255, 0, 0) and Picture(shot)(5, 5) == (0, 0, 0), "espelhado"

    # erros dizem o que falta
    adam(folder, "--headless", "--frames", 1, "--replay", _bad := folder / "f.jsonl", fail="abrir")
    _bad.write_text('{"steps":1,"input":{"nome":"voa"}}')
    adam(folder, "--headless", "--replay", _bad, fail="não tem a animação voa")
    (folder / "game.lua").write_text('function step(s) adam.data("../x") end')
    adam(folder, "--headless", "--frames", 1, fail="sem pasta")
