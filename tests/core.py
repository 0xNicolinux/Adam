import json
import subprocess
import sys
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    script = folder / "game.lua"
    entity = {"id": "a", "x": 0, "y": 0, "w": 3, "h": 4, "body": {"vx": 2, "ay": 1}}
    scene = folder / "scene.json"
    scene.write_text(json.dumps({"frame": 0, "entities": [entity]}))
    script.write_text("""
function step(s,i)
  local a=adam.find(s,"a")
  local wall=adam.spawn(s,{id="wall",x=4,y=0,w=1,h=10})
  adam.each(s,"body",function(e,b) adam.integrate(e,1) end)
  s.hit=adam.resolve(a,wall,0.5)
  s.overlap=adam.overlap(a,wall)
  adam.remove(s,"wall")
  return s
end""")

    def run():
        return subprocess.run(
            [sys.argv[1], "--restricted", "--game", tmp, "--headless", "--frames", "1"],
            text=True,
            capture_output=True,
            check=False,
            timeout=5,
        )

    state = json.loads(run().stdout)["state"]
    (a,) = state["entities"]
    assert state["hit"] and not state["overlap"]
    assert (a["x"], a["y"], a["body"]["vx"]) == (1, 1, -1)
    script.write_text('function step(s,i) adam.spawn(s,{id="a"}) return s end')
    failure = run()
    assert (
        failure.returncode
        and "frame 1" in failure.stderr
        and "duplicate" in failure.stderr
    )
    scene.write_text(
        json.dumps({"entities": [entity], "assets": {"broken": "missing.png"}})
    )
    failure = run()
    assert failure.returncode and "missing.png" in failure.stderr

    new = folder / "prototype"
    tool = [sys.executable, "tools/adam.py"]
    subprocess.run([*tool, "new", new, "--sem-briefing"], check=True)
    trace = folder / "trace"
    result = subprocess.run(
        [sys.argv[1], "--agent", "--game", new, "--trace", trace],
        input=(new / "smoke.jsonl").read_text(),
        text=True,
        capture_output=True,
        check=True,
    )
    assert json.loads(result.stdout)["entities"][0]["x"] == 500
    changes = subprocess.check_output(
        [*tool, "changes", trace, "entities.actor.body.vx"], text=True
    )
    assert json.loads(changes)["entities.actor.body.vx"] == 240
