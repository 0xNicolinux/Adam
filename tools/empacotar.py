#!/usr/bin/env python3
"""Junta um jogo e o executável num .zip: quem recebe extrai e dá dois cliques.

    python3 tools/empacotar.py ../adam-jogos/nome [--exe build/Release/adam.exe] [--out build/jogo.zip]

O executável procura uma pasta `jogo` ao lado dele quando é aberto sem argumentos. Entram só os
arquivos que o jogo usa (scene.json, *.lua, assets/ e LEIA-ME.txt) e as licenças exigidas.
"""
import argparse
import json
import re
import struct
import sys
import zipfile
from pathlib import Path

from adam import ROOT, executable

# Avisos das bibliotecas que ficam dentro do executável
DEPS = {
    "SDL": "sdl3-src/LICENSE.txt", "SDL_ttf": "sdl3_ttf-src/LICENSE.txt", "SDL_mixer": "sdl3_mixer-src/LICENSE.txt",
    "FreeType": "freetype-src/docs/FTL.TXT", "Box2D": "box2d-src/LICENSE", "nlohmann-json": "json-src/LICENSE.MIT",
    "Lua": "lua-src/src/lua.h",
}
OWN = {"Adam": "LICENSE", "earcut": "src/third_party/earcut/LICENSE", "Noto-Sans": "src/fonts/OFL.txt",
       "SMAA": "src/third_party/smaa/LICENSE",
       "stb_image": "src/third_party/stb/stb_image.h"}

PACKED = {".bc7", ".png", ".jpg", ".ogg", ".mp3", ".flac"}  # já comprimidos: tentar de novo só gasta tempo


def without_console(data):
    """Um .exe de console abre uma janela preta junto com o jogo. O subsistema 2 (janela) evita isso."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("executável do Windows inválido")
    return data[:pe + 0x5C] + struct.pack("<H", 2) + data[pe + 0x5E:]


def cache_of(exe):
    """O CMakeCache.txt de onde saiu o executável: diz se alguma biblioteca foi lida de outra pasta."""
    found = [p / "CMakeCache.txt" for p in exe.parents if (p / "CMakeCache.txt").is_file()]
    return found[0].read_text(encoding="utf8") if found else ""


def licenses(exe, windows):
    texts = {name: ROOT / path for name, path in OWN.items()}
    deps = next((p / "_deps" for p in exe.parents if (p / "_deps").is_dir()), None)
    sources = {k.lower(): Path(v) for k, v in re.findall(r"^FETCHCONTENT_SOURCE_DIR_(\w+):\w+=(.+)$", cache_of(exe), re.M)}
    for name, path in DEPS.items():
        folder, inside = path.split("-src/", 1)
        found = [d for d in (deps and deps / path, folder in sources and sources[folder] / inside) if d and d.is_file()]
        if found:
            texts[name] = found[0]
        elif windows:  # lá tudo é embutido; no Linux a SDL pode ser a do sistema
            raise ValueError(f"não achei a licença de {name} em {deps or 'nenhuma pasta _deps'}")
    for name, path in texts.items():
        text = path.read_text(encoding="utf8", errors="replace")
        if name == "Lua":
            text = text[text.rindex("* Copyright"):].split("****")[0]
        if name == "stb_image":
            text = text[text.rindex("This software is available under 2 licenses"):].split("*/")[0]
        yield name, text


def pack(game, exe, out):
    title = json.loads((game / "scene.json").read_text(encoding="utf8"))["title"]
    data = exe.read_bytes()
    windows = data[:2] == b"MZ"
    if windows:
        data = without_console(data)
    elif b"libSDL3.so" in data:
        print("aviso: este executável usa a SDL instalada neste computador e pode não abrir em outros. Para "
              "distribuir, compile num sistema mais antigo, com as bibliotecas embutidas.", file=sys.stderr)
    files = [p for p in sorted(game.glob("*.lua")) + sorted((game / "assets").rglob("*")) if p.is_file()]
    notices = list(licenses(exe, windows))
    part = out.with_name(out.name + ".parte")  # só ganha o nome final quando está inteiro
    with zipfile.ZipFile(part, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        program = zipfile.ZipInfo(f"{title}/{title}{'.exe' if windows else ''}", (2026, 1, 1, 0, 0, 0))
        program.create_system, program.external_attr = 3, 0o100755 << 16
        program.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(program, data)
        for path in [game / "scene.json", *files]:
            packed = path.suffix in PACKED
            z.write(path, f"{title}/jogo/{path.relative_to(game).as_posix()}", zipfile.ZIP_STORED if packed else zipfile.ZIP_DEFLATED)
        if (game / "LEIA-ME.txt").is_file():
            text = (game / "LEIA-ME.txt").read_text(encoding="utf8")
            z.writestr(f"{title}/LEIA-ME.txt", text.replace("\n", "\r\n").encode("utf-8-sig"))
        for name, text in notices:
            z.writestr(f"{title}/licencas/{name}.txt", text)
    part.replace(out)
    return out


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("game", type=Path)
    a.add_argument("--exe")
    a.add_argument("--out", type=Path)
    o = a.parse_args()
    try:
        out = o.out or ROOT / "build" / (re.sub(r"\W+", "-", o.game.resolve().name) + ".zip")
        out.parent.mkdir(parents=True, exist_ok=True)
        pack(o.game.resolve(), executable(o.exe), out)
    except (ValueError, KeyError, OSError) as error:
        sys.exit(f"erro: {error}")
    print(f"{out} ({out.stat().st_size / 1e6:.1f} MB)")


if __name__ == "__main__":
    main()
