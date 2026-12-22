import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

exe, kind = sys.argv[1:]
os.environ.setdefault("SDL_AUDIO_DRIVER", "dummy")
with tempfile.TemporaryDirectory() as tmp:
    game = Path(tmp) / "first game"

    def run(*args, ok=True):
        result = subprocess.run(
            [sys.executable, "tools/adam.py", *args],
            capture_output=True,
            check=False,
            text=True,
            timeout=30,
        )
        assert (result.returncode == 0) == ok, result
        return result

    if kind in ("2d", "3d"):
        options = ["--dim", kind]
    else:
        options = ["--template", kind]
    # Sem briefing só em teste: jogo de usuário passa pelo briefing.
    options.append("--sem-briefing")
    run("new", game, *options)
    run("new", game, *options, ok=False)
    out = Path(tmp) / "review"
    run("check", game, "--exe", exe, "--out", out)
    report = json.loads((out / "report.json").read_text())
    assert report["ready"] and report["human_review"] == "pending"
    assert len((out / "trace.jsonl").read_text().splitlines()) == report["frames"]
    expected = game / "expected.json"
    expected.write_text('{"frame":-1}')
    bad = Path(tmp) / "bad"
    run("check", game, "--exe", exe, "--out", bad, ok=False)
    assert "frame" in json.loads((bad / "report.json").read_text())["error"]
    assert (out / "report.json").read_text() != (bad / "report.json").read_text()
