"""Apoio dos testes de caixa-preta: jogos temporários, agente JSONL e pixels."""

import json
import os
import struct
import subprocess
import sys
import tempfile
from contextlib import contextmanager
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / "tests" / "fixtures"
EXE = sys.argv[1] if len(sys.argv) > 1 else None
NO_BOARD = "precisa de uma placa de vídeo com Vulkan"
KEEP = "function step(s, input) return s end"


def needs_board(text):
    """Numa máquina sem Vulkan, encerra o teste como pulado. Com ADAM_VULKAN=1, a falta dele é falha."""
    if NO_BOARD in text and os.environ.get("ADAM_VULKAN") != "1":
        print("sem placa com Vulkan: teste pulado")
        sys.exit(77)


@contextmanager
def game(scene=None, rules=KEEP, draw=None):
    """Uma pasta de jogo que some no fim do teste."""
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp) / "caso"
        (folder / "assets").mkdir(parents=True)
        write(folder, scene={} if scene is None else scene, rules=rules, draw=draw)
        yield folder


def write(folder, scene=None, rules=None, draw=None):
    if scene is not None:
        text = scene if isinstance(scene, str) else json.dumps(scene)
        (folder / "scene.json").write_text(text, encoding="utf8")
    for name, code in (("game.lua", rules), ("draw.lua", draw)):
        if code is not None:
            (folder / name).write_text(code, encoding="utf8")


def adam(*args, lines=None, fail=None, code=0):
    """Executa a engine. Com lines, devolve as respostas; com fail, exige a mensagem."""
    data = None if lines is None else "".join(json.dumps(x) + "\n" for x in lines)
    done = subprocess.run([EXE, *map(str, args)], input=data, capture_output=True, encoding="utf8", timeout=60)
    needs_board(done.stderr + done.stdout)
    if fail:
        assert done.returncode and fail in done.stderr + done.stdout, (fail, done.stderr, done.stdout)
        return None
    assert done.returncode == code, (done.returncode, done.stderr, done.stdout)
    return [json.loads(line) for line in done.stdout.splitlines()]


def agent(folder, *lines, options=(), code=0):
    return adam(folder, "--agent", *options, lines=lines, code=code)


class Picture:
    """Pixels de uma captura BMP."""

    def __init__(self, path):
        self.data = Path(path).read_bytes()
        self.start, = struct.unpack_from("<I", self.data, 10)
        self.w, self.h = struct.unpack_from("<ii", self.data, 18)
        self.bytes = struct.unpack_from("<H", self.data, 28)[0] // 8

    def __call__(self, x, y):
        row = (self.w * self.bytes + 3) // 4 * 4
        line = y if self.h < 0 else self.h - 1 - y
        at = self.start + line * row + x * self.bytes
        return self.data[at + 2], self.data[at + 1], self.data[at]

    def near(self, x, y, color, slack=2):
        got = self(x, y)
        assert all(abs(a - b) <= slack for a, b in zip(got, color)), ((x, y), got, color)

    def colors(self, x0, y0, x1, y1):
        return {self(x, y) for x in range(x0, x1) for y in range(y0, y1)}


def picture(folder, draw=None, **options):
    """Desenha o primeiro estado e devolve os pixels."""
    if draw is not None:
        write(folder, draw=draw)
    shot = folder / "captura.bmp"
    extra = [x for k, v in options.items() for x in (f"--{k}", v)]
    adam(folder, "--headless", "--frames", 0, "--shot", shot, *extra)
    return Picture(shot)
