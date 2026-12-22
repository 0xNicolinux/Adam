"""Copia para um jogo novo os recursos que o modelo declara em kit.json."""

import json
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from library import ROOT


def retarget(source, dest, pack):
    """Copia um GLB separando as texturas por pacote, pois os nomes se repetem."""
    data = source.read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    doc = json.loads(data[20 : 20 + size])
    for image in doc.get("images", []):
        uri = image.get("uri")
        if not uri or uri.startswith("data:"):
            continue
        texture = (source.parent / uri).resolve()
        if not texture.is_relative_to(source.parent.resolve()):
            raise ValueError(f"textura fora da pasta do modelo: {uri}")
        copy = dest.parent / pack / texture.name
        copy.parent.mkdir(exist_ok=True)
        shutil.copyfile(texture, copy)
        image["uri"] = f"{pack}/{texture.name}"
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    rest = data[20 + size :]
    header = struct.pack("<4sII", b"glTF", 2, 20 + len(text) + len(rest))
    dest.write_bytes(header + struct.pack("<I4s", len(text), b"JSON") + text + rest)


def check(kit, root=ROOT):
    missing = sorted(p for p in kit["packs"] if not (root / "packs" / p).is_dir())
    if missing:
        raise ValueError(
            "faltam assets. Rode: python3 tools/install_assets.py " + " ".join(missing)
        )
    if kit.get("sounds") and not shutil.which("ffmpeg"):
        raise ValueError("o kit precisa de ffmpeg para converter os sons")


def apply(kit, folder, root=ROOT):
    check(kit, root)
    assets = folder / "assets"
    credits = ["# Créditos dos assets", ""]
    for name, path in kit.get("models", {}).items():
        pack = path.split("/")[0]
        retarget(root / "packs" / path, assets / f"{name}.glb", pack)
        credits.append(f"- {name}.glb: {path} (Kenney, CC0 1.0)")
    for name, path in kit.get("sounds", {}).items():
        subprocess.run(
            ["ffmpeg", "-loglevel", "error", "-i", root / "packs" / path]
            + ["-ar", "48000", "-ac", "1", "-c:a", "pcm_s16le", assets / f"{name}.wav"],
            check=True,
        )
        credits.append(f"- {name}.wav: {path} (Kenney, CC0 1.0)")
    (assets / "CREDITOS.md").write_text("\n".join(credits) + "\n")
