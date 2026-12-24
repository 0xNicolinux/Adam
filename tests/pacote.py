"""O .zip de distribuição: extraído noutro lugar, o executável acha o jogo sozinho."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

from support import EXE, ROOT, needs_board

with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    out, game = tmp / "jogo.zip", tmp / "origem"
    shutil.copytree(ROOT / "templates/platformer", game)
    (game / "assets").mkdir(exist_ok=True)
    (game / "assets" / "CREDITOS.md").write_text("créditos", encoding="utf8")
    (game / "LEIA-ME.txt").write_text("leia", encoding="utf8")
    title = json.loads((game / "scene.json").read_text(encoding="utf8"))["title"]
    subprocess.run([sys.executable, "tools/empacotar.py", game, "--exe", EXE, "--out", out], cwd=ROOT, check=True)
    with zipfile.ZipFile(out) as z:
        names = z.namelist()
        z.extractall(tmp / "é aqui")  # caminho com acento e espaço
    folder = tmp / "é aqui" / title
    program = folder / (title + (".exe" if os.name == "nt" else ""))
    program.chmod(0o755)
    assert {"jogo/game.lua", "jogo/assets/CREDITOS.md", "LEIA-ME.txt", "licencas/Adam.txt", "licencas/stb_image.txt"} <= {
        n.split("/", 1)[1] for n in names}
    assert not any("smoke" in n or "/arte/" in n for n in names)
    # sem dizer a pasta do jogo, e a partir de outra pasta
    done = subprocess.run([program, "--headless", "--frames", "120", "--shot", tmp / "foto.png"], cwd=tmp, capture_output=True,
                          encoding="utf8", timeout=60)
    needs_board(done.stderr)
    assert done.returncode == 0, done.stderr
    assert (tmp / "foto.png").stat().st_size > 1_000
    assert not list(tmp.glob("*.parte")), "sobrou o arquivo provisório"
    # sem a pasta jogo, o aviso de sempre
    (folder / "jogo").rename(folder / "outro")
    assert subprocess.run([program, "--headless"], capture_output=True, timeout=60).returncode == 1
