"""Busca telas de jogos no OpenGame Game UI Database, sem depender do servidor deles.

    python3 tools/telas.py aviao garage --estilo stylized-3d
    python3 tools/telas.py --tipos
    python3 tools/telas.py --ver harbor-dash/race-hud harbor-dash/kart-builder

O catálogo vem uma vez do GitHub e a busca é local. As imagens ficam guardadas depois de
vistas; na primeira vez elas saem do endereço de arquivos do OpenGame, com novas tentativas.
Uso livre, menos vender as imagens: github.com/opengamehq/game-ui-database (LICENSE.md).
"""

import argparse
import collections
import json
import os
import shutil
import subprocess
import sys
import time
import unicodedata
import urllib.error
import urllib.request
from pathlib import Path

CATALOGUE = "https://raw.githubusercontent.com/opengamehq/game-ui-database/main/data/catalogue.json"
FILES = "https://gui.opengame.io"
CACHE = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "adam" / "telas"


def fetch(url, target, tries=4):
    """Baixa uma vez; erro do servidor tenta de novo, com espera."""
    if target.is_file():
        return target
    target.parent.mkdir(parents=True, exist_ok=True)
    for attempt in range(tries):
        try:
            request = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
            with urllib.request.urlopen(request, timeout=30) as answer:
                data = answer.read()
            part = target.with_suffix(target.suffix + ".part")
            part.write_bytes(data)
            part.replace(target)
            return target
        except (urllib.error.URLError, TimeoutError, ConnectionError) as error:
            if attempt == tries - 1 or getattr(error, "code", 500) in (403, 404):
                raise ValueError(f"não foi possível baixar {url}: {error}") from None
            time.sleep(2 ** attempt)


def plain(text):
    return "".join(c for c in unicodedata.normalize("NFD", str(text).lower()) if not unicodedata.combining(c))


def search(sets, words, style=None, kind=None):
    """Telas em que todas as palavras aparecem, com as do nome da tela primeiro."""
    words, found = [plain(w) for w in words], []
    for order, group in enumerate(sets):
        if style and style != group["a"]:
            continue
        about = plain(" ".join([group["n"], group["r"], group.get("f") or "", group["d"], group["a"], *group["g"]]))
        for screen in group["x"]:
            if kind and kind != screen["t"]:
                continue
            label = plain(f'{screen["l"]} {screen["t"]}')
            if all(w in label or w in about for w in words):
                found.append((-sum(w in label for w in words), order, group, screen))
    found.sort(key=lambda item: item[:2])
    return [(group, screen) for _, _, group, screen in found]


def view(sets, name, width):
    """Baixa uma tela e devolve o arquivo, em JPG quando há como converter."""
    group_id, _, screen_id = name.partition("/")
    group = next((g for g in sets if g["s"] == group_id), None)
    if not group:
        raise ValueError(f"conjunto desconhecido: {group_id}")
    screens = [x for x in group["x"] if not screen_id or x["s"] == screen_id]
    if not screens:
        raise ValueError(f"{group_id} não tem {screen_id}; tem: " + ", ".join(x["s"] for x in group["x"]))
    for screen in screens:
        file = f'{screen["s"]}.{screen["h"]}.{width}.webp'
        target = fetch(f"{FILES}/i/{group_id}/{file}", CACHE / group_id / file)
        if shutil.which("ffmpeg"):
            image = target.with_suffix(".jpg")
            if not image.is_file():
                subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", target, "-q:v", "3", image], check=True)
            target = image
        yield target


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("words", nargs="*", metavar="palavra", help="em inglês: tela, jogo, gênero ou aparência")
    parser.add_argument("--estilo", help="como pixel-art ou stylized-3d")
    parser.add_argument("--tipo", help="como hud, title, garage ou results")
    parser.add_argument("--limite", type=int, default=20)
    parser.add_argument("--tipos", action="store_true", help="lista os estilos e tipos")
    parser.add_argument("--ver", nargs="+", metavar="CONJUNTO[/TELA]", help="baixa e mostra o caminho das imagens")
    parser.add_argument("--largura", type=int, choices=(480, 960, 1920), default=960)
    parser.add_argument("--atualizar", action="store_true", help="baixa o catálogo de novo")
    args = parser.parse_args()
    file = CACHE / "catalogue.json"
    if args.atualizar:
        file.unlink(missing_ok=True)
    sets = json.loads(fetch(CATALOGUE, file).read_text(encoding="utf8"))["sets"]
    if args.tipos:
        for title, values in (("estilos", (g["a"] for g in sets)), ("tipos", (x["t"] for g in sets for x in g["x"]))):
            print(title + ":", ", ".join(f"{k} ({n})" for k, n in collections.Counter(values).most_common()))
    elif args.ver:
        for name in args.ver:
            for image in view(sets, name, args.largura):
                print(image)
    else:
        found = search(sets, args.words, args.estilo, args.tipo)
        for group, screen in found[: args.limite]:
            print(f'{group["s"]}/{screen["s"]}  [{screen["t"]}, {group["a"]}]  {screen["l"]} · lembra {group["r"]}')
        print(f"{len(found)} telas. Para ver: python3 tools/telas.py --ver CONJUNTO/TELA")


if __name__ == "__main__":
    try:
        main()
    except ValueError as error:
        sys.exit(f"erro: {error}")
