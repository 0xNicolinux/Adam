"""Roda jogos de prova sem janela e compara partidas. Usado pelos testes de estado e de física."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

EXE = Path(sys.argv.pop(1)).resolve()
SALTO = int(sys.argv.pop(1))  # uma foto a cada tantos quadros
if "ADAM_TODO_QUADRO" in os.environ:
    SALTO = 1
FOLGA = 4 if "ADAM_SEM_PLACA" in os.environ else 1  # na CI, o sanitizador e os outros testes dividem quatro núcleos
JOGOS = Path(__file__).resolve().parent / "jogos"
ESPERADO = Path(__file__).resolve().parent / "esperado"


def confere_resumo(teste, nome, linha):
    """O resumo do último quadro é o de sempre, em qualquer sistema. Um campo novo em um componente o muda:
    scripts/check.py --atualiza grava o de agora."""
    arquivo = ESPERADO / f"{nome}.txt"
    if "ADAM_ATUALIZA" in os.environ:
        arquivo.write_text(linha + "\n", encoding="utf8")
    teste.assertEqual(linha, arquivo.read_text(encoding="utf8").strip(),
                      f"tests/esperado/{nome}.txt: a partida mudou. Se era a intenção, rode scripts/check.py --atualiza")


def roda(jogo, *args):
    return subprocess.run([EXE, jogo, "--headless", *map(str, args)], capture_output=True, text=True,
                          encoding="utf8", timeout=300 * FOLGA)


def resumos(jogo, *args):
    r = roda(jogo, "--hashes", *args)
    assert r.returncode == 0, r.stderr
    return r.stdout.splitlines()


def diferenca(jogo, pasta, inteira, quadro, *args):
    """Primeiro quadro em que a partida continuada difere da inteira, ou None."""
    foto = pasta / f"{quadro:06}.foto"
    continuada = resumos(jogo, "--load", foto, *args)
    esperada = inteira[quadro:quadro + len(continuada)]
    assert len(continuada) > 0 and len(continuada) == len(esperada), (quadro, len(continuada))
    return next((q for q, (a, b) in enumerate(zip(continuada, esperada), quadro) if a != b), None)


def diferencas(quadros, compara):
    """Os quadros cuja continuação difere, comparados em paralelo."""
    with ThreadPoolExecutor(4) as grupo:
        return [(q, d) for q, d in zip(quadros, grupo.map(compara, quadros)) if d is not None]


class ComPasta(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.pasta = Path(pasta.name)

    def copia(self, original, regras=None, componentes=None):
        """Cópia de um jogo de prova, com um dos arquivos trocado."""
        pasta = self.pasta / "jogo da maré"
        shutil.copytree(JOGOS / original, pasta, dirs_exist_ok=True)
        for nome, texto in (("game.luau", regras), ("components.luau", componentes)):
            if texto is not None:
                (pasta / nome).write_text(texto, encoding="utf8")
        return pasta
