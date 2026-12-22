"""Baixa os pacotes CC0 da Kenney descritos em packs.json, conferindo o SHA-256.

    python3 tools/install_assets.py --list
    python3 tools/install_assets.py                      # todos (~62 MB)
    python3 tools/install_assets.py mini-dungeon nature-kit

O destino é $ADAM_ASSETS; sem a variável, ~/Projetos/BrainAssets quando existe,
senão ~/.local/share/adam/assets. Nada é gravado no repositório.
"""

import argparse
import hashlib
import json
import shutil
import stat
import sys
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from library import ROOT

MANIFEST = Path(__file__).with_name("packs.json")
ALLOWED = {
    "png",
    "jpg",
    "ogg",
    "wav",
    "glb",
    "gltf",
    "bin",
    "mtl",
    "obj",
    "fbx",
    "txt",
    "tmx",
    "tsx",
    "ttf",
    "xml",
    "json",
}
MAX_EXTRACTED = 200_000_000


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def download(pack, dest):
    if dest.exists() and sha256(dest) == pack["sha256"]:
        return
    url = urllib.parse.urlsplit(pack["url"])
    if url.scheme != "https" or url.hostname != "opengameart.org":
        raise ValueError("URL fora da origem conhecida: " + pack["url"])
    dest.parent.mkdir(parents=True, exist_ok=True)
    partial = dest.with_suffix(".part")
    fetch(pack["url"], partial)
    if sha256(partial) != pack["sha256"]:
        partial.unlink()
        raise ValueError("SHA-256 diferente do manifesto; nada foi instalado")
    partial.replace(dest)


def fetch(url, partial, attempts=6):
    """A origem pode ser lenta: retoma de onde parou em vez de recomeçar."""
    for attempt in range(1, attempts + 1):
        have = partial.stat().st_size if partial.exists() else 0
        headers = {"User-Agent": "adam-assets"}
        if have:
            headers["Range"] = f"bytes={have}-"
        try:
            request = urllib.request.Request(url, headers=headers)
            with urllib.request.urlopen(request, timeout=120) as reply:
                with partial.open("ab" if reply.status == 206 else "wb") as out:
                    while block := reply.read1(65536):
                        out.write(block)
                length = reply.headers.get("Content-Length")
                if length is None or partial.stat().st_size >= int(length) + (
                    have if reply.status == 206 else 0
                ):
                    return
        except urllib.error.HTTPError as error:
            if error.code == 416:  # já estava completo
                return
            if attempt == attempts:
                raise
        except (TimeoutError, OSError):
            if attempt == attempts:
                raise
        print(f"  conexão interrompida, retomando ({attempt}/{attempts})", flush=True)
    raise TimeoutError("download incompleto; rode de novo para retomar")


def extract(archive, folder):
    """Extrai só extensões conhecidas, sem sair da pasta do pacote."""
    with zipfile.ZipFile(archive) as zipped:
        if sum(i.file_size for i in zipped.infolist()) > MAX_EXTRACTED:
            raise ValueError("pacote maior que o esperado")
        staging = folder.with_name(folder.name + ".part")
        shutil.rmtree(staging, ignore_errors=True)
        for item in zipped.infolist():
            name = Path(item.filename)
            if (
                name.is_absolute()
                or ".." in name.parts
                or "\\" in item.filename
                or ":" in item.filename
                or stat.S_ISLNK(item.external_attr >> 16)
            ):
                raise ValueError(f"caminho recusado: {item.filename}")
            if item.is_dir() or name.suffix.lower()[1:] not in ALLOWED:
                continue
            target = staging / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(zipped.read(item))
    staging.replace(folder)


def register(root, pack, folder):
    """Mantém catalog.json para tools/asset.py informar licença e origem."""
    path = root / "catalog.json"
    rows = json.loads(path.read_text()) if path.exists() else []
    if any(r["id"] == pack["id"] for r in rows):
        return
    files = [
        {"path": f.relative_to(root).as_posix(), "size": f.stat().st_size}
        for f in sorted(folder.rglob("*"))
        if f.is_file()
    ]
    rows.append({**pack, "files": files})
    path.write_text(json.dumps(rows, indent=2, ensure_ascii=False) + "\n")


def install(names, root=ROOT):
    packs = {p["id"]: p for p in json.loads(MANIFEST.read_text())}
    unknown = set(names) - set(packs)
    if unknown:
        raise ValueError("pacote desconhecido: " + ", ".join(sorted(unknown)))
    for name in names or sorted(packs):
        folder = root / "packs" / name
        if folder.is_dir():
            print(f"já instalado  {name}")
        else:
            archive = root / "downloads" / f"oga-{name}.zip"
            print(f"baixando      {name}", flush=True)
            download(packs[name], archive)
            folder.parent.mkdir(parents=True, exist_ok=True)
            extract(archive, folder)
        register(root, packs[name], folder)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("packs", nargs="*")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--root", type=Path, default=ROOT)
    args = parser.parse_args()
    if args.list:
        for pack in json.loads(MANIFEST.read_text()):
            have = "x" if (args.root / "packs" / pack["id"]).is_dir() else " "
            print(f"[{have}] {pack['id']:24} {pack['license']}  {pack['description']}")
        sys.exit()
    try:
        install(args.packs, args.root)
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        sys.exit(f"erro: {error}")
    print(f"acervo em {args.root}")
