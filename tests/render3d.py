"""Desenho 3D: luz, sombra, texturas, billboards e HUD com imagem e texto."""

import struct
import sys
import tempfile
import zlib
from pathlib import Path

from support import fixture, run

exe = sys.argv[1]


def png(path):
    """Devolve uma função pixel(x, y) de um PNG RGBA de 8 bits."""
    data = Path(path).read_bytes()
    at, body = 8, b""
    while at < len(data):
        size, = struct.unpack_from(">I", data, at)
        kind, chunk = data[at + 4 : at + 8], data[at + 8 : at + 8 + size]
        if kind == b"IHDR":
            width, height, depth, color = struct.unpack_from(">IIBB", chunk)
            assert depth == 8 and color in (2, 6)
            step = 3 if color == 2 else 4
        if kind == b"IDAT":
            body += chunk
        at += size + 12
    raw, stride = zlib.decompress(body), width * step
    rows, previous = [], bytearray(stride)
    for y in range(height):
        mode, row = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1 : (y + 1) * (stride + 1)])
        for i in range(stride):
            a = row[i - step] if i >= step else 0
            b, c = previous[i], previous[i - step] if i >= step else 0
            if mode == 1:
                row[i] = (row[i] + a) & 255
            elif mode == 2:
                row[i] = (row[i] + b) & 255
            elif mode == 3:
                row[i] = (row[i] + (a + b) // 2) & 255
            elif mode == 4:
                p = a + b - c
                near = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
                row[i] = (row[i] + near) & 255
        rows.append(row)
        previous = row
    # Coordenadas na tela lógica de 960 x 540.
    return lambda x, y: tuple(rows[y * height // 540][x * width // 960 * step :][:3])


with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp)
    game = fixture("render3d", out)

    def capture(name, draw=None):
        if draw:
            (game / "draw.lua").write_text(draw)
        shot = out / f"{name}.png"
        run([exe, "--play", game, "--shot", shot])
        return png(shot)

    # A vitrine inteira desenha sem erros.
    pixel = capture("tour")
    assert pixel(45, 45)[0] > 150 and pixel(45, 45)[1] < 100  # selo no HUD

    # De cima: luz a 45 graus vinda de +x joga a sombra para -x.
    top = """
function draw(s)
  gfx.camera(0,20,0.01, 0,0,0, 20)
  gfx.light{direction={1,1,0}, ambient=0.3, intensity=0.7, shadows=%s}
  gfx.plane(0,0,0, 40,40, 0xffffff)
  gfx.box(0,2,0, 2,2,2, 0xff0000)
  gfx.overlay()
  gfx.round_box(10,10,100,60,8, 0x00ff00)
end
"""
    lit, shaded = capture("lit", top % "false"), capture("shadow", top % "true")
    ground, under = (750, 270), (390, 270)
    assert shaded(*ground) == lit(*ground), (shaded(*ground), lit(*ground))
    assert lit(*under) == lit(*ground), lit(*under)
    assert shaded(*under)[0] < lit(*under)[0] - 60, (shaded(*under), lit(*under))
    # ambient 0.3 + 0.7 * cos 45 = 0.79 do branco
    assert abs(lit(*ground)[0] - 203) <= 3, lit(*ground)
    assert lit(50, 40) == (0, 255, 0)

    # O degradê de fundo continua depois do passe de sombra.
    sky = capture("sky", """
function draw(s)
  gfx.gradient(0x0000ff, 0x0000ff)
  gfx.camera(0,20,0.01, 0,0,0, 20)
  gfx.light{direction={1,1,0}, shadows=true}
  gfx.ball(0,0,0, 1,1,1, 0xff0000)
end
""")
    assert sky(50, 270) == (0, 0, 255), sky(50, 270)

    # Sem gfx.light o sombreamento padrão continua o mesmo de antes.
    flat = capture("flat", "function draw(s) gfx.camera(0,20,0.01, 0,0,0, 20) gfx.plane(0,0,0,40,40,0x808080) end")
    assert flat(480, 270) == (128, 128, 128), flat(480, 270)

    # Textura JPG e billboard PNG com recorte transparente.
    pixel = capture(
        "texture",
        """
function draw(s)
  gfx.gradient(0x0000ff, 0x0000ff)
  gfx.camera(0,0,10, 0,0,0, 10)
  gfx.box(-4,0,0, 3,3,1, 0xffffff, {texture="piso.jpg", unlit=true})
  gfx.billboard("selo", 3,0,0, 4,4, {anchor="center"})
end
""",
    )
    assert pixel(250, 240)[2] < 200, "textura do box"
    assert pixel(642, 270)[0] > 180, "billboard"
    assert pixel(540, 170) == (0, 0, 255), "canto transparente do billboard"

    for code, message in [
        ('gfx.image("../selo.png",0,0)', "invalid asset"),
        ("gfx.light{direction={0,0,0}}", "direction"),
    ]:
        (game / "draw.lua").write_text(f"function draw(s) {code} end")
        run([exe, "--play", game, "--shot", out / "x.png"], fail=message)

    (game / "shared.lua").write_text("return {distance=3}")
    (game / "game.lua").write_text("""
local m=require("shared")
function step(s) s.distance=m.distance return s end""")
    (game / "draw.lua").write_text("""
local m=require("shared")
local created=false
function draw(s)
  gfx.camera(0,0,10,0,0,0,10)
  gfx.push()
  gfx.translate(m.distance,0,0)
  gfx.rotate(0,0,90)
  if created then gfx.mesh("tri")
  else
    gfx.mesh("tri",{{0,-1,0},{2,-1,0},{1,1,0}},{0xff0000,0xff0000,0xff0000})
    created=true
  end
  gfx.pop()
  gfx.box(0,0,0,1,1,1,0x00ff00)
  gfx.overlay()
  gfx.rect(10,10,100,100,0x800000)
  gfx.blend("add")
  gfx.rect(10,10,100,100,0x008000)
  gfx.blend("normal")
  gfx.rect(200,100,60,60,0xffffff)
  gfx.bloom(1,.8,4)
  gfx.text(20,440,"← ↑ → ↓",0xffffff,{size=36})
end""")
    shot = out / "geometry.png"
    stats, = run([exe, "--play", game, "--agent"],
                 lines=[{"profile": True, "steps": 3, "shot": str(shot)}])
    assert stats["state"]["distance"] == 3 and stats["steps"] == 3
    assert stats["mean_ms"] >= stats["render_ms"] > 0
    assert len(stats["frame_ms"]) == 3 and max(stats["frame_ms"]) == stats["max_ms"]
    pixel = png(shot)
    assert pixel(642,216)[0] > 200
    assert pixel(480,270)[1] > 150
    assert pixel(40,40)[:2] == (128,128)
    assert pixel(262,130)[0] > 0, pixel(262,130)
    for code, message in [("gfx.pop()", "without push"), ("gfx.push()", "unbalanced"),
                          ('gfx.mesh("x",{{1,2,3}})', "invalid mesh")]:
        (game / "draw.lua").write_text(f"function draw(s) {code} end")
        run([exe, "--play", game, "--shot", shot], fail=message)
