"""Runtime 2D de ponta a ponta: agente, piloto, replay, trace, save e erros."""

import json
import sys
import tempfile
from pathlib import Path

from support import bmp_width, fixture, run

exe = sys.argv[1]

with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp)
    game = fixture("pong", out)
    cli = [exe, "--restricted", "--game", game]

    # Piloto com fita, captura e replay idênticos.
    tape, shot = out / "inputs.jsonl", out / "capture.bmp"
    (report,) = run([*cli, "--headless", "--auto", "--frames", "600", "--record", tape, "--shot", shot])
    assert report["state"]["frame"] == 600 and report["state"]["score"] > 0, report
    assert report["ticks_per_second"] > 0 and report["mean_ms"] >= 0 and report["renderer"]
    assert shot.read_bytes()[:2] == b"BM" and bmp_width(shot) == 1240
    assert len(tape.read_text().splitlines()) == 600
    (replay,) = run([*cli, "--headless", "--replay", tape, "--trace", out / "trace.jsonl"])
    assert replay["state"] == report["state"]
    rows = [json.loads(x) for x in (out / "trace.jsonl").read_text().splitlines()]
    assert len(rows) == 600 and rows[-1]["state"] == report["state"]
    (default,) = run([*cli, "--headless"])
    assert default["state"]["frame"] == 600

    # Entradas do agente, uma por vez.
    states = run(
        [*cli, "--agent"],
        lines=[{}, *[{"steps": 1, "input": i} for i in [{"up": True}, {"mouse": 480}, {"axis": -1}]]],
    )
    assert [s["entities"][0]["y"] for s in states] == [228, 221, 228, 221]
    assert states[-1]["frame"] == 3

    # Save, load, reload e falhas recuperáveis.
    save = out / "save.json"
    replies = run(
        [*cli, "--agent"],
        lines=[
            {"steps": 30, "save": str(save)},
            {"steps": 40},
            {"load": str(save)},
            {"steps": 40},
            {"reload": True},
            {"load": str(out / "missing.json")},
            {"steps": 1, "profile": True},
        ],
    )
    saved, later, restored, again, reloaded, error, profile = replies
    assert restored == saved and again == later and reloaded == later
    assert "error" in error
    assert profile["state"]["frame"] == 71 and profile["steps"] == 111
    assert profile["max_ms"] >= profile["mean_ms"] >= 0
    (final,) = run([*cli, "--headless", "--load", save, "--frames", "5", "--save", out / "end.json"])
    assert final["state"]["frame"] == 35
    assert json.loads((out / "end.json").read_text())["state"] == final["state"]
    other = out / "other.json"
    other.write_text(json.dumps({**json.loads(save.read_text()), "project": "outro"}))
    (refused,) = run([*cli, "--agent"], lines=[{"load": str(other)}])
    assert "incompatible" in refused["error"]
    (blocked,) = run([*cli, "--agent", "--record", out / "t"], lines=[{"reload": True}])
    assert "recording" in blocked["error"]

    # Linha de comando e erros das regras.
    run([exe, "--headless"], fail="--game")
    run([*cli, "--nope"], fail="--nope")
    run([*cli, "--agent"], lines=[{"steps": -1}], fail="steps out of range")
    run([*cli, "--headless", "--replay", tape, "--record", tape], fail="simultaneous")
    (game / "game.lua").write_text('function step() error("test failure") end')
    run([*cli, "--headless"], fail="test failure")
