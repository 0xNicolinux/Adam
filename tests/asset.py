"""Verifica a conversão de imagem e áudio de tools/asset.py."""

import struct
import subprocess
import sys
import tempfile
from pathlib import Path

TOOL = Path(__file__).resolve().parents[1] / "tools" / "asset.py"

with tempfile.TemporaryDirectory() as folder:
    base = Path(folder)
    (base / "foto.bmp").write_bytes(
        b"BM" + struct.pack("<IHHIIiiHHIIiiII", 58, 0, 0, 54, 40, 1, 1, 1, 24, 0, 4, 0, 0, 0, 0)
        + b"\x00\x00\xff\x00")
    samples = b"\x00\x00\x00\x3f" * 8
    (base / "som.wav").write_bytes(
        b"RIFF" + struct.pack("<I", 36 + len(samples)) + b"WAVEfmt "
        + struct.pack("<IHHIIHH", 16, 3, 1, 48000, 192000, 4, 32)
        + b"data" + struct.pack("<I", len(samples)) + samples)
    command = [sys.executable, str(TOOL), "--root", str(base), "add",
               str(base / "foto.bmp"), str(base / "som.wav"), "--game", str(base / "jogo")]
    subprocess.run(command, check=True, capture_output=True)
    assets = base / "jogo" / "assets"
    assert (assets / "foto.png").read_bytes().startswith(b"\x89PNG")
    assert (assets / "som.wav").read_bytes() == (base / "som.wav").read_bytes()
    credits = (assets / "CREDITOS.md").read_text(encoding="utf8")
    assert "foto.png: revisar" in credits and "som.wav: revisar" in credits
    again = subprocess.run(command, capture_output=True, text=True)
    assert again.returncode and "Já existe" in again.stderr, "não pode sobrescrever"
print("asset ok")
