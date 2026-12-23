"""O .zip de distribuição: extraído noutro lugar, o executável acha o jogo sozinho."""

import os
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

from support import EXE, ROOT

with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    out = tmp / "demo.zip"
    subprocess.run([sys.executable, "tools/empacotar.py", "demo/quinta-marcha", "--exe", EXE, "--out", out], cwd=ROOT, check=True)
    with zipfile.ZipFile(out) as z:
        names = z.namelist()
        z.extractall(tmp / "é aqui")  # caminho com acento e espaço
    folder = tmp / "é aqui" / "Quinta Marcha"
    program = folder / ("Quinta Marcha" + (".exe" if os.name == "nt" else ""))
    program.chmod(0o755)
    assert {"jogo/game.lua", "jogo/assets/CREDITOS.md", "LEIA-ME.txt", "licencas/Adam.txt", "licencas/stb_image.txt"} <= {
        n.split("/", 1)[1] for n in names}
    assert not any("smoke" in n or "/arte/" in n for n in names)
    # sem dizer a pasta do jogo, e a partir de outra pasta
    subprocess.run([program, "--headless", "--frames", "120", "--shot", tmp / "foto.png"], cwd=tmp, check=True, timeout=60)
    assert (tmp / "foto.png").stat().st_size > 10_000
    # sem a pasta jogo, o aviso de sempre
    (folder / "jogo").rename(folder / "outro")
    assert subprocess.run([program, "--headless"], capture_output=True, timeout=60).returncode == 1
