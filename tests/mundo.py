"""As duas fases feitas só de arquivos de cena. Com pedaços que abrem e fecham, a imagem é a mesma de quando
tudo está aberto desde o começo: nada surge nem some à vista."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from malhas import le_png

EXE = Path(sys.argv.pop(1)).resolve()
JOGOS = Path(__file__).resolve().parent / "jogos"
# Em volta de cada abertura e no meio do caminho.
QUADROS = {"degraus": (0, 180, 420, 660, 900, 1200), "vale": (0, 40, 600, 1010, 1040, 1700)}


class Mundo(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.pasta = Path(pasta.name)

    def aberta(self, nome):
        """Uma cópia da fase em que nenhum pedaço depende da distância."""
        copia = self.pasta / nome
        shutil.copytree(JOGOS / nome, copia)
        texto = (copia / "fase.scene.luau").read_text(encoding="utf8")
        novo, trocas = re.subn(r"openWithin = \d+", "openWithin = 0", texto)
        self.assertGreater(trocas, 2)
        (copia / "fase.scene.luau").write_text(novo, encoding="utf8")
        return copia

    def foto(self, pedido):
        jogo, quadro, nome = pedido
        arquivo = self.pasta / f"{nome}.png"
        # O driver da AMD deixa 128 bytes para trás ao sair.
        ambiente = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0"}
        r = subprocess.run([EXE, jogo, "--headless", "--validate", "--size", "480x270", "--steps", str(quadro),
                            "--shot", arquivo], env=ambiente, capture_output=True, text=True, encoding="utf8", timeout=300)
        self.assertEqual(r.returncode, 0, r.stderr)
        return [n for linha in le_png(arquivo)[2] for ponto in linha for n in ponto]

    def test_nada_surge_a_vista(self):
        pedidos = [(jogo, quadro, f"{nome}{quadro}{jogo.parent.name}")
                   for nome, quadros in QUADROS.items() for aberta in (self.aberta(nome),)
                   for quadro in quadros for jogo in (JOGOS / nome, aberta)]
        with ThreadPoolExecutor(4) as grupo:
            fotos = list(grupo.map(self.foto, pedidos))
        for (jogo, quadro, _), pedacos, tudo in zip(pedidos[::2], fotos[::2], fotos[1::2]):
            with self.subTest(jogo.name, quadro=quadro):
                # As contas da placa arredondam a última casa conforme a ordem dos objetos.
                self.assertLessEqual(max(abs(a - b) for a, b in zip(pedacos, tudo)), 2)

    def test_o_que_pode_mudar_tem_a_mesma_cara(self):
        """O vale com cada mapa e terreno em carve, dividido em pedaços, sem que nada tenha mudado."""
        copia = self.pasta / "vale"
        shutil.copytree(JOGOS / "vale", copia)
        trocas = 0
        for cena in copia.glob("*.scene.luau"):
            novo, vezes = re.subn(r'"look", "body", (called = "\w+", )model = ("[^"]+\.(?:map|terrain)\.luau"), '
                                  r'kind = "fixed", shape = "mesh", solid = "[^"]+"', r'"carve", \1carveFile = \2',
                                  cena.read_text(encoding="utf8"))
            cena.write_text(novo, encoding="utf8")
            trocas += vezes
        self.assertEqual(trocas, 5)
        pedidos = [(jogo, quadro, f"{quadro}{i}") for quadro in (40, 1010, 1700)
                   for i, jogo in enumerate((JOGOS / "vale", copia))]
        with ThreadPoolExecutor(4) as grupo:
            fotos = list(grupo.map(self.foto, pedidos))
        for (_, quadro, _), inteiro, pedacos in zip(pedidos[::2], fotos[::2], fotos[1::2]):
            with self.subTest(quadro=quadro):
                # A borda de cada bloco pode cair no ponto ao lado: a imagem dos quadrados é outra.
                diferentes = sum(abs(a - b) > 8 for a, b in zip(inteiro, pedacos))
                self.assertLess(diferentes / len(inteiro), 0.002)


if __name__ == "__main__":
    unittest.main()
