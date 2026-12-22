"""studio: partida com draw.lua 3D (save, replay, som) e editor de cenas GLB."""

import json
import sys
import tempfile
from pathlib import Path

from support import fixture, png_colors, run

exe = sys.argv[1]


def move(steps, **keys):
    return {"steps": steps, "input": keys}


def canvas(out):
    game = fixture("canvas3d", out)
    cli = [exe, "--play", game]
    shot, later, save = out / "a.png", out / "b.png", out / "save.json"
    rows = [
        {"shot": str(shot)},
        {**move(30, right=True), "save": str(save)},
        {**move(120, right=True), "shot": str(later)},
        {"load": str(save)},
        move(120, right=True),
        {"load": str(out / "missing.json")},
    ]
    start, saved, moved, restored, again, error = run([*cli, "--agent"], lines=rows)
    assert start["frame"] == 0 and moved["frame"] == 150
    assert moved["score"] >= 1 and moved["entities"][0]["position"][0] > 3
    assert restored == saved and again == moved and "error" in error
    (straight,) = run([*cli, "--agent"], lines=[move(150, right=True)])
    assert straight == moved
    size, colors = png_colors(shot)
    assert size == (1440, 810) and len(colors) > 50
    assert shot.read_bytes() != later.read_bytes()

    single = out / "single.png"
    (state,) = run([*cli, "--shot", single])
    assert state["frame"] == 0 and len(png_colors(single)[1]) > 50
    (state,) = run([*cli, "--validate"])
    assert state["frame"] == 0

    draw = game / "draw.lua"
    for code, message in [
        ("while true do end", "draw instruction limit"),
        ('gfx.shader("missing")', "missing shaders"),
        ('gfx.model("../x",0,0,0)', "no folders"),
        ("gfx.camera(0,0,0,0,0,0,1)", "invalid camera"),
    ]:
        draw.write_text(f"function draw(s) {code} end")
        run([*cli, "--shot", single], fail=message)


def editor(out):
    game = fixture("models", out)
    scene = game / "scene.json"
    saved, shot = out / "edited.json", out / "editor.png"
    replies = run(
        [exe, scene, "--agent"],
        lines=[
            {},
            {"select": "side", "move": [1, 0, 0], "shot": str(shot)},
            {"undo": True},
            {"redo": True},
            {"rotate": 15, "scale": 2},
            {"select": "missing"},
            {"scale": -1},
            {"add": {"id": "new", "model": "plain.glb", "position": [0, 0, 0]}},
            {"delete": True, "save": str(saved)},
        ],
    )
    start, moved, undone, redone, turned, missing, invalid, added, deleted = replies
    assert start["models"] == 2 and start["triangles"] == 18
    assert start["nodes"]["top"]["world"] == [-1, 2, 0]  # filho segue o pai
    assert moved["nodes"]["side"]["world"] == [3, 0, 1]
    assert undone["nodes"] == start["nodes"] and redone["nodes"] == moved["nodes"]
    side = turned["scene"]["entities"][2]
    assert side["yaw"] == 60 and side["scale"] == 2
    assert "missing node" in missing["error"] and "invalid scale" in invalid["error"]
    assert added["triangles"] == 24 and "new" not in deleted["nodes"]
    assert json.loads(saved.read_text()) == deleted["scene"]
    assert len(png_colors(shot)[1]) > 20
    for extra in ([], ["--clean"]):
        image = out / f"view{len(extra)}.png"
        run([exe, scene, *extra, "--shot", image])
        assert png_colors(image)[0] == (960, 540)
    (info,) = run([exe, "--model", game / "assets/pyramid.glb"])
    assert info == {"triangles": 6, "min": [-0.5, 0, -0.5], "max": [0.5, 1, 0.5]}
    run([exe], fail="uso: studio")

    # Partida sem renderer "lua": o editor desenha o estado das regras.
    play = out / "play.png"
    (state,) = run(
        [exe, "--play", game, "--agent"],
        lines=[{**move(10, right=True), "shot": str(play)}],
    )
    assert abs(state["entities"][2]["position"][0] - 3) < 1e-6
    assert len(png_colors(play)[1]) > 20


with tempfile.TemporaryDirectory() as tmp:
    canvas(Path(tmp))
    editor(Path(tmp))
