"""draw.lua 2D: comandos, sprites, sons da cena, captura e limites."""

import json
import sys
import tempfile
from pathlib import Path

from support import bmp_pixel, bmp_width, fixture, run

exe = sys.argv[1]

with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp)
    game = fixture("sprites", out)
    cli = [exe, "--restricted", "--game", game, "--play"]
    before, after = out / "before.bmp", out / "after.bmp"
    first, second = run(
        [*cli, "--agent"],
        lines=[
            {"shot": str(before)},
            {"steps": 25, "input": {"right": True}, "shot": str(after)},
        ],
    )
    assert second["frame"] == 25 and second["entities"][0]["x"] == 200
    assert second["sounds"][0]["key"] == "blip"
    assert bmp_width(before) == 960
    assert bmp_pixel(before, 105, 110) == (255, 0, 255)  # sprite
    assert bmp_pixel(before, 135, 110) == (0, 255, 0)
    assert bmp_pixel(after, 105, 110) == (16, 32, 48)  # o sprite andou
    assert bmp_pixel(after, 205, 110) == (255, 0, 255)
    assert bmp_pixel(after, 500, 300) == (255, 0, 0)  # circle
    assert bmp_pixel(after, 100, 500) == (0, 255, 0)  # line
    assert bmp_pixel(after, 730, 120) == (0, 0, 255)  # tri

    for code, message in [
        ("while true do end", "draw instruction limit"),
        ('sprite("nope",0,0,1,1)', "unknown sprite"),
        ("os.exit()", "os"),
    ]:
        (game / "draw.lua").write_text(f"function draw(s) {code} end")
        run([*cli, "--headless", "--frames", "1", "--shot", out / "x.bmp"], fail=message)
    scene = json.loads((game / "scene.json").read_text())
    for key, value, message in [
        ("assets", {"dot": "../dot.png"}, "invalid asset"),
        ("wav", {"blip": "../blip.wav"}, "invalid WAV"),
    ]:
        (game / "scene.json").write_text(json.dumps({**scene, key: value}))
        run([*cli, "--headless", "--frames", "1"], fail=message)
