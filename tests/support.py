"""Utilidades dos testes de caixa-preta: agente JSONL e leitura de capturas."""

import json
import os
import shutil
import struct
import subprocess
import zlib
from pathlib import Path

FIXTURES = Path(__file__).resolve().parent / "fixtures"
os.environ.setdefault("SDL_AUDIO_DRIVER", "dummy")
if os.name != "nt" and os.uname().sysname == "Linux":
    os.environ["SDL_VIDEODRIVER"] = "offscreen"


def fixture(name, folder):
    """Copia a fixture para que o teste possa alterar os arquivos."""
    target = Path(folder) / name
    shutil.copytree(FIXTURES / name, target)
    return target


def run(command, *, lines=None, fail=None):
    data = None if lines is None else "".join(json.dumps(x) + "\n" for x in lines)
    result = subprocess.run(
        [str(c) for c in command],
        input=data,
        capture_output=True,
        text=True,
        check=False,
        timeout=60,
    )
    if fail:
        assert result.returncode and fail in result.stderr, (fail, result.stderr)
        return None
    assert result.returncode == 0, result.stderr
    return [json.loads(line) for line in result.stdout.splitlines()]


def bmp_pixel(path, x, y):
    """(r, g, b) de uma captura BMP de 24 ou 32 bits."""
    data = Path(path).read_bytes()
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    bits, = struct.unpack_from("<H", data, 28)
    size = bits // 8
    row = (width * size + 3) // 4 * 4
    line = y if height < 0 else height - 1 - y
    at = offset + line * row + x * size
    return data[at + 2], data[at + 1], data[at]


def bmp_width(path):
    return struct.unpack_from("<i", Path(path).read_bytes(), 18)[0]


def png_colors(path):
    """Tamanho e cores distintas (amostradas) de um PNG RGB ou RGBA de 8 bits."""
    data = Path(path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path
    at, body = 8, b""
    while at < len(data):
        size, = struct.unpack_from(">I", data, at)
        kind, chunk = data[at + 4 : at + 8], data[at + 8 : at + 8 + size]
        if kind == b"IHDR":
            width, height, depth, color = struct.unpack_from(">IIBB", chunk)
            assert depth == 8 and color in (2, 6), (depth, color)
            step = 3 if color == 2 else 4
        if kind == b"IDAT":
            body += chunk
        at += size + 12
    raw, stride = zlib.decompress(body), width * step
    previous, colors = bytearray(stride), set()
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
        previous = row
        if y % 4 == 0:
            colors.update(bytes(row[i : i + 3]) for i in range(0, stride, step * 4))
    return (width, height), colors
