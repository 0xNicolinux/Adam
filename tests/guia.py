"""O jogo do guia, montado com os arquivos que estão na página, abre e ganha."""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

EXE = Path(sys.argv[1]).resolve()
texto = (Path(__file__).resolve().parents[1] / "docs/guia.md").read_text(encoding="utf8")
arquivos = dict(re.findall(r"^\*\*`([^`]+)`\*\*\n\n```\w+\n(.*?)^```$", texto, re.M | re.S))
assert {"components.luau", "game.luau", "hud.rml", "tapes/win.jsonl"} <= arquivos.keys(), arquivos.keys()
with tempfile.TemporaryDirectory(dir=EXE.parent) as dono:
    jogo = Path(dono) / "jogo" if len(sys.argv) < 4 else Path(sys.argv[3])
    for nome, conteudo in arquivos.items():
        (jogo / nome).parent.mkdir(parents=True, exist_ok=True)
        (jogo / nome).write_text(conteudo, encoding="utf8")
    imagens = ["--shots", dono, "--size", "640x360"] if sys.argv[2] == "imagens" else []
    prazo = 800 if "ADAM_SEM_PLACA" in os.environ else 100  # a CI desenha pelo processador
    r = subprocess.run([EXE, jogo, "--check", *imagens], capture_output=True, text=True, encoding="utf8", timeout=prazo)
    assert r.returncode == 0, r.stdout + r.stderr
