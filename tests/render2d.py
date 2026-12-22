"""Desenho 2D: fontes com acentos, imagens PNG/JPG, formas e erros."""

import json
import shutil
import sys
import tempfile
from pathlib import Path

from support import FIXTURES, bmp_pixel, fixture, run

exe = sys.argv[1]
FONTS = FIXTURES.parents[1] / "src" / "assets" / "fonts"

with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp)
    game = fixture("render2d", out)
    shutil.copy(FONTS / "NotoSans-Bold.ttf", game / "assets" / "Jogo.ttf")
    cli = [exe, "--restricted", "--game", game, "--play", "--headless", "--frames", "1"]
    shot = out / "shot.bmp"
    run([*cli, "--shot", shot])

    def near(x, y, rgb, slack=6):
        got = bmp_pixel(shot, x, y)
        assert all(abs(a - b) <= slack for a, b in zip(got, rgb)), (x, y, got, rgb)

    def inked(x0, y0, x1, y1):
        return len({bmp_pixel(shot, x, y) for x in range(x0, x1, 2) for y in range(y0, y1, 2)})

    near(5, 5, (16, 32, 48), 0)  # box
    near(950, 2, (250, 0, 5))  # degradê: vermelho em cima, azul embaixo
    near(950, 97, (5, 0, 250))
    near(340, 370, (192, 57, 43))  # circle
    near(830, 400, (63, 125, 78))  # tri
    near(875, 56, (192, 57, 43), 20)  # PNG
    near(600, 190, (31, 63, 70), 30)  # JPG
    assert inked(60, 50, 420, 80) > 8  # texto TTF antialiasado

    # Sondas de texto: medidas, fonte antiga e alinhamento.
    (game / "draw.lua").write_text(
        """
function draw(s)
  local w, h = measure("ção", 2)
  assert(w == 48 and h == 16, "medida antiga")
  local a = measure("coracao", {size=20})
  local b = measure("coracao", {size=40})
  assert(b > a * 1.8 and b < a * 2.2, "medida TTF")
  local _, one = measure("Maçã", {size=20})
  local _, two = measure("Maçã\\nMaçã", {size=20})
  assert(two > one * 1.7, "quebra de linha")
  local iw, ih = image_size("selo")
  assert(iw == 64 and ih == 64, "tamanho da imagem")
  text(480, 100, "■■■", 0xffffff, {size=40, align="right"})
  text(10, 300, "Ação", 0xffffff, 3)
end
"""
    )
    run([*cli, "--shot", shot])
    assert inked(490, 100, 600, 150) == 1, "align=right passou do ponto"

    for code, message in [
        ('text(0,0,"a",0,{font="../x.ttf"})', "invalid font"),
        ('text(0,0,"a",0,{font="nada.ttf"})', "failed loading font"),
        ('text(0,0,"a",0,{align="meio"})', "invalid alignment"),
        ('image("../selo.png",0,0)', "invalid asset"),
        ('image("nada.png",0,0)', "failed loading"),
        ("polygon({1,2,3},0)", "flat list"),
    ]:
        (game / "draw.lua").write_text(f"function draw(s) {code} end")
        run([*cli, "--shot", shot], fail=message)

    # Filtro: um xadrez 2x1 ampliado mistura as cores só no linear.
    scene = json.loads((game / "scene.json").read_text())
    shutil.copy(FIXTURES / "sprites" / "assets" / "dot.png", game / "assets" / "dot.png")
    seen = {}
    for name in ("linear", "nearest"):
        (game / "scene.json").write_text(json.dumps({**scene, "filter": name}))
        (game / "draw.lua").write_text('function draw(s) image("dot.png",100,100,400,200) end')
        run([*cli, "--shot", shot])
        seen[name] = {bmp_pixel(shot, x, 200) for x in range(100, 500, 4)}
    assert len(seen["nearest"]) <= 2 < len(seen["linear"]), seen
