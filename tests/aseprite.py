"""Um .aseprite escrito aqui, com dois quadros, uma etiqueta e um pivô, vira um sprite que a engine abre."""
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
L, A = 4, 6


def texto(t):
    return struct.pack("<H", len(t)) + t.encode()


def pedaco(tipo, corpo):
    return struct.pack("<IH", len(corpo) + 6, tipo) + corpo


def quadro(ms, *pedacos):
    corpo = b"".join(pedacos)
    return struct.pack("<IHHHHI", len(corpo) + 16, 0xF1FA, len(pedacos), ms, 0, len(pedacos)) + corpo


def cel(cor, x):
    pontos = bytes([*cor, 255]) * (2 * A)
    return pedaco(0x2005, struct.pack("<HhhBHh5x", 0, x, 0, 255, 2, 0) + struct.pack("<HH", 2, A) + zlib.compress(pontos))


camada = pedaco(0x2004, struct.pack("<HHHHHHBBBB", 1, 0, 0, 0, 0, 0, 255, 0, 0, 0) + texto("corpo"))
etiqueta = pedaco(0x2018, struct.pack("<H8x", 1) + struct.pack("<HHBH10x", 0, 1, 0, 0) + texto("walk"))
fatia = pedaco(0x2022, struct.pack("<III", 1, 2, 0) + texto("pes") + struct.pack("<IiiIIii", 0, 0, 0, L, A, 2, A - 1))
quadros = quadro(100, camada, etiqueta, fatia, cel((255, 0, 0), 0)) + quadro(200, cel((0, 0, 255), 2))
cabeca = struct.pack("<IHHHHHIH", 128 + len(quadros), 0xA5E0, 2, L, A, 32, 1, 100).ljust(128, b"\0")

with tempfile.TemporaryDirectory() as dono:
    jogo = Path(dono) / "jogo"
    (jogo / "assets").mkdir(parents=True)
    (jogo / "a.aseprite").write_bytes(cabeca + quadros)
    (jogo / "components.luau").write_text("return {}")
    (jogo / "game.luau").write_text('return { start = function()\n'
                                    '\tlocal it = spawn("look", { model = "assets/a.sprite.luau" })\n'
                                    '\tspawn("motion", { figure = it, clip = "walk", moment = 0.15 })\nend, step = function() end }\n')
    subprocess.run([sys.executable, ROOT / "tools/aseprite.py", jogo / "a.aseprite", jogo / "assets/a", "--tall", "1.5"],
                   check=True, stdout=subprocess.DEVNULL)
    folha = (jogo / "assets/a.sprite.luau").read_text(encoding="utf8")
    # O segundo quadro dura o dobro, então entra duas vezes. O pivô fica um ponto acima do fundo.
    assert 'image = "assets/a.png"' in folha and "foot = 1," in folha and "rate = 10 " in folha, folha
    assert "walk = { frames = { { 0, 0 }, { 1, 0 }, { 1, 0 } }" in folha, folha
    comando = [sys.argv[1], jogo, "--headless", "--steps", "2"]
    if sys.argv[2] == "imagens":
        comando += ["--shot", Path(dono) / "a.png", "--size", "64x64"]
    r = subprocess.run(comando, capture_output=True, text=True, encoding="utf8")
    assert r.returncode == 0, r.stderr
