#!/usr/bin/env python3
"""Comprime as imagens do palco para a placa (BC7): um quarto da memória de vídeo, metade do disco.

  python3 tools/folhas.py ../adam-jogos/nome/assets                 o que mudou desde a última vez
  python3 tools/folhas.py ../adam-jogos/nome/assets --guardar DIR   e move os PNG originais para DIR

Entram as folhas citadas nos NOME_mapa.json, com _n e _m, e as camadas de chão citadas nos .bloco.
Com --guardar, um .bc7 que falte é refeito a partir dos PNG de DIR.
Se o PNG continuar em assets/, a engine usa o PNG: é o que se quer durante o trabalho na arte.
Imagens que o jogo também desenha com image() precisam continuar em PNG: use --menos.
"""
import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def sheets(assets):
    names = set()
    for path in assets.glob("*_mapa.json"):
        entries = json.loads(path.read_text(encoding="utf8"))
        if isinstance(entries, dict):
            names |= {e[0] for e in entries.values() if isinstance(e, list) and len(e) >= 8 and isinstance(e[0], str)}
    return names


def grounds(assets):
    names = set()
    for path in assets.glob("*.bloco"):
        with path.open("rb") as stream:
            mark, count = stream.read(8), struct.unpack("<III", stream.read(12))[2]
            if not mark.startswith(b"PALCO1"):
                continue
            for _ in range(count):
                size = struct.unpack("<fI", stream.read(8))[1]
                names.add(stream.read(size).decode())
    return names


def pack(exe, kind, source, target, shape, small):
    with tempfile.TemporaryDirectory() as box:
        raw = Path(box) / "bruto"
        subprocess.run([exe, kind, source, raw, *([shape] if shape else [])], check=True)
        data = raw.read_bytes()
    if small:  # sem o primeiro nível, o arquivo começa na metade do tamanho
        w, h, levels, _ = struct.unpack("<4I", data[8:24])
        data = data[:8] + struct.pack("<4I", w // 2, h // 2, levels - 1, 0) + data[24 + w * h:]
    body = zlib.compress(data[24:], 9)
    target.write_bytes(data[:20] + struct.pack("<I", len(data) - 24) + body)
    return source.stat().st_size, target.stat().st_size


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("assets", type=Path)
    parser.add_argument("--guardar", type=Path, metavar="DIR", help="move para DIR os PNG já comprimidos")
    parser.add_argument("--menos", nargs="*", default=[], metavar="NOME", help="folhas que ficam em PNG")
    parser.add_argument("--meia", default="", metavar="REGEX", help="folhas em que _n e _m ficam com metade da resolução")
    parser.add_argument("--exe", type=Path, default=next((p for p in (ROOT / "build/folhas", ROOT / "build/folhas.exe",
                        ROOT / "build/Release/folhas.exe") if p.exists()), ROOT / "build/folhas"))
    args = parser.parse_args()
    if not args.exe.exists():
        parser.error("compile antes: cmake --build build --target folhas")
    jobs = []

    def ask(kind, name, shape=None):
        source, target = args.assets / f"{name}.png", args.assets / f"{name}.bc7"
        small = kind in ("normal", "material") and bool(args.meia) and bool(re.fullmatch(args.meia, name[:-2]))
        if args.guardar and not source.exists() and not target.exists():
            source = args.guardar / source.name
        if source.exists():
            fresh = target.exists() and target.stat().st_mtime >= source.stat().st_mtime
            jobs.append((kind, source, target, shape, small, fresh))
    for name in sorted(sheets(args.assets) - set(args.menos)):
        shape = args.assets / f"{name}.png"
        if args.guardar and not shape.exists():
            shape = args.guardar / shape.name
        ask("cor", name), ask("normal", name + "_n", shape), ask("material", name + "_m", shape)
    for name in sorted(grounds(args.assets) - set(args.menos)):
        ask("chao", name), ask("material", name + "_n")
    todo = [j for j in jobs if not j[5]]
    before = after = 0
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 2)) as pool:
        for a, b in pool.map(lambda j: pack(args.exe, *j[:5]), todo):
            before, after = before + a, after + b
    if args.guardar:
        args.guardar.mkdir(parents=True, exist_ok=True)
        for _, source, *_ in jobs:
            if source.parent != args.guardar:
                shutil.move(source, args.guardar / source.name)
    print(f"{len(todo)} imagens: {before / 1e6:.0f} MB em PNG, {after / 1e6:.0f} MB em BC7")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf8")
    main()
