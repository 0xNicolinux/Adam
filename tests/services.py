"""Exercise public services through the restricted JSONL runtime."""

import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

SCENE = {
    "frame": 0,
    "entities": [{"id": "hero", "x": 0, "y": 2, "w": 1, "h": 1, "color": "ffff00"}],
    "camera": {"x": 2, "y": 1, "zoom": 2, "w": 800, "h": 600},
    "fx": {"seed": 123},
}
SCRIPT = """
function step(s, i)
  if s.frame == 0 then
    adam.emit(s,"ready",{level=3})
    adam.schedule(s,"pulse",1,"pulse",12,2)
    adam.schedule(s,"open",4,"stale")
    adam.schedule(s,"open",1,"open")
    adam.burst(s.fx,3,{x=2,y=3,life=3,speed=30,gravity=18})
    local grid={{0,1,0},{0,1,0},{0,0,0}}
    s.path=adam.path(grid,1,1,3,1)
    s.same=adam.path(grid,2,3,2,3)
    grid[3][2]=1
    s.blocked=adam.path(grid,1,1,3,1) or false
    s.invalid=adam.path(grid,-1,0,1,1) or false
    local obstacles={{id="far",x=60,y=0,w=2,h=50},{id="thin",x=5,y=0,w=0.1,h=50}}
    local hero=s.entities[1]
    s.collision=adam.sweep(hero,120,30,obstacles)
    s.ray=adam.raycast(200,3,-200,0,obstacles)
    s.parallel=adam.raycast(0,55,100,0,obstacles) or false
    s.contacts=adam.slide(hero,120,30,obstacles)
    s.away=adam.sweep(hero,-1,0,obstacles) or false
    local cx,cy=adam.project(s.camera,5,2)
    s.projected={cx,cy}
    s.unprojected={adam.unproject(s.camera,cx,cy)}
    adam.follow(s.camera,1000,1500,1,{x=0,y=0,w=1200,h=800})
  else
    adam.particles(s.fx)
  end
  if s.frame==4 then s.cancelled=adam.cancel(s,"pulse") end
  local events=adam.poll(s)
  s.count=#events
  s.first=events[1]
  s.second=events[2]
  if s.frame==1 then adam.emit(s,"later") end
  local clip={frames={"idle","step","run"},ticks=2,loop=false}
  s.sprite,s.index,s.finished=adam.animation(clip,s.frame)
  clip.loop=true
  s.looped=adam.animation(clip,s.frame)
  s.value=adam.tween(4,16,s.frame,4,"smooth")
  return s
end
"""


def run(folder, commands, *, error=None):
    result = subprocess.run(
        [sys.argv[1], "--game", str(folder), "--restricted", "--agent"],
        input="".join(json.dumps({"steps": steps}) + "\n" for steps in commands),
        text=True,
        capture_output=True,
        check=False,
        timeout=8,
    )
    if error:
        assert result.returncode and error in result.stderr, result.stderr
        return None
    assert result.returncode == 0, result.stderr
    return [json.loads(line) for line in result.stdout.splitlines()]


with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    (folder / "scene.json").write_text(json.dumps(SCENE))
    script = folder / "game.lua"
    script.write_text(SCRIPT)
    frames = run(folder, [1] * 7)
    s = frames[0]
    assert s["path"] == [
        {"x": x, "y": y}
        for x, y in [(1, 1), (1, 2), (1, 3), (2, 3), (3, 3), (3, 2), (3, 1)]
    ]
    assert s["same"] == [{"x": 2, "y": 3}] and not s["blocked"] and not s["invalid"]
    assert s["collision"]["id"] == "thin" and s["collision"]["nx"] == -1
    assert math.isclose(s["collision"]["t"], 4 / 120)
    assert s["ray"]["id"] == "far" and s["ray"]["nx"] == 1
    assert not s["parallel"] and not s["away"]
    assert s["entities"][0]["x"] == 4 and s["entities"][0]["y"] == 32
    assert len(s["contacts"]) == 1
    assert s["projected"] == [406, 302] and s["unprojected"] == [5, 2]
    assert (s["camera"]["x"], s["camera"]["y"]) == (1000, 650)
    assert [f["count"] for f in frames] == [1, 2, 1, 1, 0, 0, 0]
    assert [f["first"]["name"] for f in frames[:4]] == [
        "ready",
        "pulse",
        "later",
        "pulse",
    ]
    assert frames[1]["second"]["name"] == "open" and frames[1]["first"]["data"] == 12
    assert frames[4]["cancelled"] and "timers" not in frames[4]
    assert frames[2]["sprite"] == "step" and frames[2]["value"] == 10
    assert (
        not frames[5]["finished"]
        and frames[6]["finished"]
        and frames[6]["sprite"] == "run"
    )
    assert frames[6]["looped"] == "idle" and frames[6]["value"] == 16
    assert len(frames[1]["fx"]["particles"]) == 3 and "particles" not in frames[3]["fx"]
    assert frames[1]["fx"]["particles"][0]["y"] != 3
    assert run(folder, [2, 5]) == [frames[1], frames[6]]
    for command, message in [
        ('adam.schedule(s,"a",1,"a",nil,0)', "period"),
        ("adam.animation({frames={}},0)", "frames"),
        ("adam.project({x=0,y=0,zoom=0},1,2)", "zoom"),
    ]:
        script.write_text(f"function step(s,i) {command} return s end")
        run(folder, [1], error=message)

    # Exact corner contact, sliding parallel to a wall and a second impact
    # along the tangent must not leak velocity into an obstacle.
    script.write_text("""
function step(s, i)
  local floor={id="floor",x=-50,y=10,w=100,h=1}
  local wall={id="wall",x=5,y=-10,w=1,h=40}
  local e=s.entities[1]
  e.body={vx=20,vy=15}
  s.contacts=adam.slide(e,20,15,{floor,wall})
  s.parallel=adam.raycast(0,10,20,0,{floor}) or false
  s.reverse=adam.sweep({x=8,y=8,w=1,h=1},-4,0,{wall})
  s.safe=not adam.overlap(e,floor) and not adam.overlap(e,wall)
  s.fx.capacity=2
  s.count=adam.burst(s.fx,30,{life=4})
  s.extra=adam.burst(s.fx,1)
  adam.follow(s.camera,-20,90,0.8,{x=-50,y=-30,w=100,h=80})
  s.empty=adam.path({},1,1,1,1) or false
  return s
end
""")
    (scene,) = run(folder, [1])
    actor = scene["entities"][0]
    assert (actor["x"], actor["y"]) == (4, 9) and scene["safe"]
    assert actor["body"] == {"vx": 0, "vy": 0}
    assert [x["id"] for x in scene["contacts"]] == ["wall", "floor"]
    assert scene["reverse"]["t"] == 0.5 and not scene["parallel"]
    assert not scene["empty"] and scene["count"] == 2 and scene["extra"] == 0
    assert (scene["camera"]["x"], scene["camera"]["y"]) == (0, 10)
