"""Leva um recurso do acervo para um jogo, no formato que a Adam carrega.

    python3 tools/asset.py find palm --kind imagem
    python3 tools/asset.py add BrainAssets/packs/1-bit-pack/.../tiles.png --game ../adam-jogos/meu_jogo

Imagens viram PNG. Áudio em WAV, OGG, MP3 ou FLAC e fontes são copiados; outros áudios
viram WAV. A origem e a licença ficam registradas em assets/CREDITOS.md.
"""

import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from library import EXT, ROOT  # noqa: E402

IMAGES = {".png", ".jpg", ".jpeg", ".webp", ".bmp", ".tga", ".tif", ".tiff"}
AUDIO = {".wav", ".ogg", ".mp3", ".flac", ".aif", ".aiff", ".opus", ".m4a"}
DIRECT = {".wav", ".ogg", ".mp3", ".flac"}
FONTS = {".ttf", ".otf"}


def index(root):
    """Lista (caminho relativo, licença) de tudo o que há no acervo."""
    rows = []
    catalog = root / "catalog.json"
    packs = json.loads(catalog.read_text()) if catalog.exists() else []
    for pack in packs:
        rows.extend((f["path"], f"{pack['license']} · {pack['author']} · {pack['source']}")
                    for f in pack["files"])
    local = root / "local.jsonl"
    if local.exists():
        with local.open() as stream:
            rows.extend((r["path"], r["rights"]) for r in map(json.loads, stream))
    return rows


def find(root, terms, kind, limit):
    hits = []
    for path, rights in index(root):
        low = path.lower()
        if all(t.lower() in low for t in terms) and (
                not kind or EXT.get(Path(path).suffix.lower()[1:]) == kind):
            hits.append((path, rights))
    for path, rights in hits[:limit]:
        print(f"{root / path}\t{rights}")
    print(f"{min(len(hits), limit)} de {len(hits)} resultados", file=sys.stderr)


def rights_of(root, source):
    if source.is_relative_to(root):
        rel = source.relative_to(root).as_posix()
        for path, rights in index(root):
            if path == rel:
                return rights
    return "revisar"


def ffmpeg(source, dest, *options):
    subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-n", "-i", str(source),
                    *options, str(dest)], check=True)


def convert(source, folder, name):
    ext = source.suffix.lower()
    if ext in IMAGES:
        dest = folder / f"{name}.png"
    elif ext in AUDIO:
        dest = folder / f"{name}{ext if ext in DIRECT else '.wav'}"
    elif ext in FONTS:
        dest = folder / f"{name}{ext}"
    else:
        raise SystemExit(f"Formato sem suporte na engine: {ext or source.name}")
    if dest.exists():
        raise SystemExit(f"Já existe: {dest}. Use --name para escolher outro nome.")
    folder.mkdir(parents=True, exist_ok=True)
    if ext == dest.suffix:
        shutil.copyfile(source, dest)
    elif ext in IMAGES:
        ffmpeg(source, dest, "-frames:v", "1")
    else:
        ffmpeg(source, dest, "-c:a", "pcm_s16le")
    return dest


def add(root, sources, game, name):
    if name and len(sources) > 1:
        raise SystemExit("--name só vale para um arquivo.")
    folder = game.resolve() / "assets"
    for source in sources:
        source = source.resolve(strict=True)
        stem = name or re.sub(r"[^A-Za-z0-9_-]+", "_", source.stem)
        if not re.fullmatch(r"[A-Za-z0-9_-]+", stem):
            raise SystemExit(f"Nome inválido: {stem}")
        rights = rights_of(root, source)
        dest = convert(source, folder, stem)
        with (folder / "CREDITOS.md").open("a", encoding="utf8") as credits:
            credits.write(f"- {dest.name}: {rights} · origem `{source}`\n")
        print(dest)
        if not rights.startswith("CC0"):
            print(f"  atenção: licença '{rights}'. Confira antes de publicar.", file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", type=Path, default=ROOT)
    commands = parser.add_subparsers(dest="command", required=True)
    search = commands.add_parser("find", help="procura no acervo")
    search.add_argument("terms", nargs="*")
    search.add_argument("--kind", choices=["imagem", "audio", "fonte"])
    search.add_argument("--limit", type=int, default=20)
    put = commands.add_parser("add", help="converte e copia para um jogo")
    put.add_argument("sources", nargs="+", type=Path)
    put.add_argument("--game", type=Path, required=True)
    put.add_argument("--name")
    args = parser.parse_args()
    root = args.root.resolve()
    if args.command == "find":
        find(root, args.terms, args.kind, args.limit)
    else:
        add(root, args.sources, args.game, args.name)


if __name__ == "__main__":
    main()
