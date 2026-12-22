import json
import subprocess
import sys
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    scene = {
        "frame": 0,
        "entities": [
            {"id": "actor", "x": 120, "y": 0, "w": 32, "h": 32, "physics": "dynamic"},
            {"id": "ground", "x": 0, "y": 300, "w": 600, "h": 20, "physics": "static"},
        ],
    }
    (root / "scene.json").write_text(json.dumps(scene))
    (root / "game.lua").write_text("function step(s,i) return s end")
    cmd = [sys.argv[1], "--restricted", "--game", root, "--agent"]

    def simulate():
        return subprocess.check_output(
            cmd, input='{"steps":30}\n{"steps":150}\n', text=True
        )

    trace = simulate()
    assert trace == simulate()
    a, b = [json.loads(line)["entities"][0] for line in trace.splitlines()]
    assert 0 < a["y"] < 268 and a["body"]["vy"] > 0
    assert abs(b["y"] - 268) < 1 and abs(b["body"]["vy"]) < 1, b
