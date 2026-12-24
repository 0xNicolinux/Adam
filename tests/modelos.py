"""Cada modelo nasce pelo gerador, passa no verificador e é reprovado quando deve."""

import json
import subprocess
import sys
import tempfile
from pathlib import Path

from support import EXE, ROOT, needs_board

TEMPLATE = sys.argv[2]


def tool(*args, ok=True):
    done = subprocess.run([sys.executable, "tools/adam.py", *map(str, args)], cwd=ROOT, capture_output=True,
                          encoding="utf8", timeout=200)
    needs_board(done.stderr + done.stdout)
    assert (done.returncode == 0) == ok, done
    return done.stdout + done.stderr


def smoke(out):
    """Com mais de uma fita, cada uma tem a sua subpasta."""
    return next(out.glob("01-*-smoke"), out)


with tempfile.TemporaryDirectory() as tmp:
    game, count = Path(tmp) / "jogo novo", 0

    def check(ok=True, **files):
        global count
        count += 1
        out = Path(tmp) / f"r{count}"
        tool("check", game, "--exe", EXE, "--out", out, "--shot", ok=ok)
        return json.loads((smoke(out) / "report.json").read_text(encoding="utf8")), smoke(out)

    assert "exige briefing" in tool("new", game, "--template", TEMPLATE, ok=False) and not game.exists()
    tool("new", game, "--template", TEMPLATE, "--sem-briefing")
    tool("new", game, "--template", TEMPLATE, "--sem-briefing", ok=False)
    report, out = check()
    assert report["ready"] and report["first_frame"] == "ok" and report["human_review"] == "pending" and report["briefing"] == "teste"
    assert len((out / "trace.jsonl").read_text(encoding="utf8").splitlines()) == report["frames"]
    assert (out / "review.png").stat().st_size > 1000

    if TEMPLATE == "basico":
        assert "fora do repositório" in tool("new", "games/x", "--sem-briefing", ok=False)
        rules, expected = game / "game.lua", game / "expected.json"
        original = rules.read_text(encoding="utf8")
        assert '"entities.actor.x": 464' in tool("changes", out / "trace.jsonl", "entities.actor.x")
        for text, message in [('{"frame": -1}', "frame"), ('{"nada": 1}', "não tem esse campo"),
                              ('{"entities.actor.x": {"min": 0, "max": 9}}', "actor.x")]:
            expected.write_text(text)
            assert message in check(ok=False)[0]["error"]
        expected.write_text('{"entities.actor.x": {"min": 400, "max": 600}}')
        check()
        # outras fitas entram sozinhas, e a reprovação de uma não esconde a outra
        (game / "fitas").mkdir()
        (game / "fitas" / "parado.jsonl").write_text('{"steps": 7}\n')
        (game / "fitas" / "parado.json").write_text('{"frame": 7}')
        two = [json.loads(line) for line in tool("check", game, "--exe", EXE, "--out", Path(tmp) / "duas").splitlines()]
        assert [(r["tape"], r["ready"]) for r in two] == [("smoke", True), ("parado", True)] and two[1]["frames"] == 7
        (game / "fitas" / "parado.json").write_text('{"frame": 8}')
        two = [json.loads(line) for line in tool("check", game, "--exe", EXE, "--out", Path(tmp) / "falha", ok=False).splitlines()]
        assert [r["ready"] for r in two] == [True, False]
        (game / "fitas" / "parado.jsonl").unlink()
        # a janela desenha antes do primeiro passo: quem conta com o passo para montar o estado é reprovado
        drawing = (game / "draw.lua").read_text(encoding="utf8")
        (game / "draw.lua").write_text(drawing.replace("function draw(s)", "function draw(s)\n  if s.frame == 0 then error('faltou o estado') end", 1), encoding="utf8")
        report = check(ok=False)[0]
        assert "antes do primeiro passo" in report["error"] and "faltou o estado" in report["error"]
        (game / "draw.lua").write_text(drawing, encoding="utf8")
        # estado escondido numa variável local não sobrevive ao save
        rules.write_text("local n = 0\n" + original.replace("  return s\n", "  n = n + 1 s.n = n\n  return s\n"), encoding="utf8")
        assert "em vez de s?" in check(ok=False)[0]["error"]
        rules.write_text("function step(s)\n s.x.y = 1\nend")
        assert "jogo novo/game.lua:2:" in check(ok=False)[0]["error"]
        (game / "smoke.jsonl").write_text('{"steps": 1}\nnão\n', encoding="utf8")
        assert "smoke.jsonl:2" in check(ok=False)[0]["error"]
