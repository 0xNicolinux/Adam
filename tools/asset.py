"""Leva um recurso do acervo para um jogo, no formato que a Adam carrega.

    python3 tools/asset.py find palm --kind modelo
    python3 tools/asset.py add BrainAssets/packs/nature-kit/.../tree_palm.glb --game meu_jogo

Imagens viram PNG, áudio vira WAV PCM 16 bits e modelos viram GLB com texturas PNG
embutidas. A origem e a licença ficam registradas em assets/CREDITOS.md.
"""

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from library import EXT, ROOT  # noqa: E402

MODELS = {".glb", ".gltf", ".fbx", ".obj", ".blend"}
IMAGES = {".png", ".jpg", ".jpeg", ".webp", ".bmp", ".tga", ".tif", ".tiff"}
AUDIO = {".wav", ".ogg", ".mp3", ".flac", ".aif", ".aiff", ".opus", ".m4a"}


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


def export_model(source, dest, max_texture):
    """Roda dentro do Blender: importa, converte texturas para PNG e exporta GLB."""
    import bpy

    bpy.ops.wm.read_factory_settings(use_empty=True)
    ext = source.suffix.lower()
    if ext == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(source), use_scripts=False)
    elif ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=str(source))
    elif ext == ".obj":
        bpy.ops.wm.obj_import(filepath=str(source))
    else:
        bpy.ops.import_scene.gltf(filepath=str(source))
    with tempfile.TemporaryDirectory() as tmp:
        for number, image in enumerate(list(bpy.data.images)):
            if image.source not in {"FILE", "GENERATED"} or not image.size[0]:
                continue
            largest = max(image.size)
            if image.file_format == "PNG" and largest <= max_texture:
                continue
            copy = image.copy()
            if largest > max_texture:
                copy.scale(*(max(1, side * max_texture // largest) for side in image.size))
            copy.filepath_raw = str(Path(tmp) / f"{number}.png")
            copy.file_format = "PNG"
            copy.save()
            fresh = bpy.data.images.load(copy.filepath_raw)
            fresh.pack()
            image.user_remap(fresh)
        bpy.ops.export_scene.gltf(filepath=str(dest), export_format="GLB",
                                  export_image_format="AUTO", export_yup=True)


def convert(source, folder, name, max_texture):
    ext = source.suffix.lower()
    if ext in MODELS:
        dest = folder / f"{name}.glb"
    elif ext in IMAGES:
        dest = folder / f"{name}.png"
    elif ext in AUDIO:
        dest = folder / f"{name}.wav"
    else:
        raise SystemExit(f"Formato sem suporte na engine: {ext or source.name}")
    if dest.exists():
        raise SystemExit(f"Já existe: {dest}. Use --name para escolher outro nome.")
    folder.mkdir(parents=True, exist_ok=True)
    if ext in MODELS:
        blender = shutil.which("blender")
        if not blender:
            raise SystemExit("Blender não encontrado no PATH.")
        run = subprocess.run(
            [blender, "--background", "--factory-startup", "--disable-autoexec",
             "--python-exit-code", "1", "--python", __file__, "--",
             str(source), str(dest), str(max_texture)],
            capture_output=True, text=True)
        if run.returncode or not dest.exists():
            raise SystemExit(f"Blender falhou:\n{run.stdout[-2000:]}{run.stderr[-2000:]}")
    elif ext == ".png" or ext == ".wav" and pcm(source):
        shutil.copyfile(source, dest)
    elif ext in IMAGES:
        ffmpeg(source, dest, "-frames:v", "1")
    else:
        ffmpeg(source, dest, "-c:a", "pcm_s16le")
    return dest


def pcm(source):
    with source.open("rb") as stream:
        head = stream.read(22)
    return head[12:16] == b"fmt " and head[20:22] == b"\x01\x00"


def add(root, sources, game, name, max_texture):
    if name and len(sources) > 1:
        raise SystemExit("--name só vale para um arquivo.")
    folder = game.resolve() / "assets"
    for source in sources:
        source = source.resolve(strict=True)
        stem = name or re.sub(r"[^A-Za-z0-9_-]+", "_", source.stem)
        if not re.fullmatch(r"[A-Za-z0-9_-]+", stem):
            raise SystemExit(f"Nome inválido: {stem}")
        rights = rights_of(root, source)
        dest = convert(source, folder, stem, max_texture)
        with (folder / "CREDITOS.md").open("a") as credits:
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
    search.add_argument("--kind", choices=["modelo", "imagem", "audio"])
    search.add_argument("--limit", type=int, default=20)
    put = commands.add_parser("add", help="converte e copia para um jogo")
    put.add_argument("sources", nargs="+", type=Path)
    put.add_argument("--game", type=Path, required=True)
    put.add_argument("--name")
    put.add_argument("--max-texture", type=int, default=2048)
    args = parser.parse_args()
    root = args.root.resolve()
    if args.command == "find":
        find(root, args.terms, args.kind, args.limit)
    else:
        add(root, args.sources, args.game, args.name, args.max_texture)


if __name__ == "__main__":
    if "--" in sys.argv and "bpy" in sys.modules:
        source, dest, size = sys.argv[sys.argv.index("--") + 1:]
        export_model(Path(source), Path(dest), int(size))
    else:
        main()
