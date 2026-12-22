"""Erros de um jogo descuidado viram mensagem com arquivo, sem travar."""

import json
import subprocess
import sys
import tempfile
from pathlib import Path

from support import run

exe = sys.argv[1]
SCENE = {"frame": 0, "entities": [{"id": "a", "x": 0, "y": 0, "w": 1, "h": 1}]}
OK = "function step(s, i) return s end"


def body(code):
    return f"function step(s, i)\n {code}\n return s end"


CASES = [
    ({"lua": "function step(s, i)\n x = = 1\nend"}, "case/game.lua:2:"),
    ({"lua": body('adam.schedule(s, "x", -1, "y")')}, "em case/game.lua:2:"),
    ({"lua": "function step(s, i) end"}, "faltou `return s`"),
    ({"lua": "x = 1"}, "definir function step"),
    ({"lua": None}, "game.lua"),
    ({"lua": body("while true do end")}, "instruction limit"),
    ({"lua": body("s.v = {0/0}")}, "s.v[1]"),
    ({"lua": body("s.me = s")}, "referência circular"),
    ({"lua": body("s.f = step")}, "s.f"),
    ({"lua": body("s.m = {1, 2, k=3}")}, "s.m"),
    ({"lua": body("s.big = {} for k = 1, 300000 do s.big[k] = k end")}, "200 mil"),
    ({"lua": body('s.x = string.rep("a", 2e9)')}, "not enough memory"),
    ({"lua": body('s.sound = "coin"')}, "s.sounds"),
    ({"lua": body('s.sounds = {{key="coin"}}')}, '"coin"'),
    ({"scene": '{"entities": [}'}, "scene.json:\n* Line 1"),
    ({"scene": "[1]"}, "objeto JSON"),
    ({"scene": {"frame": 0}}, "missing entities"),
    ({"scene": {"entities": [{"id": "a", "x": 0, "y": 0, "w": "1", "h": 1}]}}, "número w"),
    ({"scene": {**SCENE, "bindings": {"jump": 3}}}, "bindings.jump"),
    ({"scene": {**SCENE, "wav": {"c": "c.wav"}}}, "c.wav"),
    ({"scene": {**SCENE, "assets": {"c": "c.png"}}}, "c.png"),
    ({"draw": "x = 1"}, "não está definida"),
    ({"draw": "function draw(s)\n box(0, 0)\nend"}, "case/draw.lua:2:"),
]

with tempfile.TemporaryDirectory() as tmp:
    game = Path(tmp) / "case"
    game.mkdir()
    for files, message in CASES:
        scene = files.get("scene", SCENE)
        (game / "scene.json").write_text(scene if isinstance(scene, str) else json.dumps(scene))
        for name, default in (("game.lua", OK), ("draw.lua", None)):
            text = files.get(name[:-4].replace("game", "lua"), default)
            (game / name).unlink(missing_ok=True)
            if text is not None:
                (game / name).write_text(text)
        shot = Path(tmp) / "shot.bmp"
        run([exe, "--game", game, "--restricted", "--headless", "--frames", "2",
             "--shot", shot], fail=message)

    # o verificador repassa o erro, sem obrigar a abrir o log
    (game / "draw.lua").unlink(missing_ok=True)
    (game / "scene.json").write_text(json.dumps(SCENE))
    (game / "game.lua").write_text(body("local x = nil; x.y = 1"))
    (game / "smoke.jsonl").write_text('{"steps": 1}\n')
    (game / "expected.json").write_text('{"frame": 1}')

    def check(expect):
        out = Path(tmp) / f"out{len(list(Path(tmp).glob('out*')))}"
        result = subprocess.run(
            [sys.executable, "tools/adam.py", "check", str(game), "--exe", exe,
             "--out", str(out)], check=False, capture_output=True, text=True, timeout=60)
        report = json.loads(result.stdout)
        assert result.returncode and expect in report["error"], report

    check("case/game.lua:2:")
    (game / "game.lua").write_text(OK)
    (game / "expected.json").write_text('{"nada": 1}')
    check("no such field")
    (game / "smoke.jsonl").write_text('{"steps": 1}\nnão\n')
    check("smoke.jsonl:2")
    (game / "scene.json").write_text("{,}")
    check("scene.json:1:2")
