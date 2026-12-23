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

    for crop in ("{0,0,1,1}", "{x=0,y=0,w=1,h=1}"):
        (game / "draw.lua").write_text(
            f'function draw(s) image("dot.png",0,0,20,20,{{src={crop}}}) end'
        )
        run([*cli, "--headless", "--frames", "1", "--shot", after])
        assert bmp_pixel(after, 10, 10) == (255, 0, 255)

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

with tempfile.TemporaryDirectory() as tmp:
    game = fixture("sprites", Path(tmp))
    shot = Path(tmp) / "arrows.bmp"
    (game / "draw.lua").write_text("""
function draw(s)
  for i,glyph in ipairs({"←","↑","→","↓"}) do
    text((i-1)*80,0,glyph,0xffffff,{size=44})
    text((i-1)*80,80,glyph,0xffffff,{size=44,font="bold"})
  end
end""")
    run([exe, "--game", game, "--play", "--headless", "--frames", "1", "--shot", shot])
    for y in (0, 80):
        shapes = {tuple(bmp_pixel(shot, x+dx, y+dy) for dy in range(0,70,5)
                        for dx in range(0,60,5)) for x in range(0,320,80)}
        assert len(shapes) == 4

with tempfile.TemporaryDirectory() as tmp:
    game = fixture("sprites", Path(tmp))
    shot = Path(tmp) / "layers.bmp"
    cli = [exe, "--game", game, "--restricted", "--play"]
    (game / "draw.lua").write_text("""
local count=0
function draw(s)
  backdrop("sky",function()
    count=count+1
    box(0,0,960,540,0x100000)
  end)
  assert(count==1)
  transform(100,100,90,2,function()
    transform(10,0,0,1,function()
      triangles({0,0,0xff0000,20,0,0xff0000,0,20,0xff0000})
    end)
    blend("add")
    box(0,-20,10,10,0x001000)
  end)
  box(10,10,10,10,0x0000ff)
end""")
    first, second = run([*cli, "--agent"], lines=[
        {"steps": 4, "profile_frames": True},
        {"steps": 2, "profile_frames": True, "shot": str(shot)},
    ])
    assert first["steps"] == 4 and second["steps"] == 2
    assert len(second["frame_ms"]) == 2 and second["state"]["frame"] == 6
    assert second["max_ms"] >= second["p95_ms"] > 0
    assert bmp_pixel(shot, 92, 128) == (255, 0, 0)
    assert bmp_pixel(shot, 130, 110) == (16, 16, 0)
    assert bmp_pixel(shot, 15, 15) == (0, 0, 255)
    for code, msg in [('backdrop("a",function() backdrop("b") end)', "nested backdrop"),
                      ('triangles({1,2,3})', "invalid triangles"),
                      ('transform(0,0,0,0,function() end)', "invalid transform")]:
        (game / "draw.lua").write_text(f"function draw(s) {code} end")
        run([*cli, "--headless", "--frames", "1", "--shot", shot], fail=msg)
