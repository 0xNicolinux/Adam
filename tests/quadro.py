"""O que os testes de imagem dividem: cenas pequenas, desenhadas sem abrir janela e com a validação do Vulkan ligada."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from malhas import le_png

EXE = Path(sys.argv.pop(1)).resolve()
TESTES = Path(__file__).resolve().parent
LUZES = TESTES / "jogos/luzes"
TAMANHO = "480x270"

COMPONENTES = "return { state = { score = 0 } }"
# De frente para a câmera, sem perspectiva. {objeto} põe as coisas. A luz rebatida tem os testes dela, em luz.py.
PALCO = """return {{ start = function()
state.eye = vector.create(0, 0, 10) state.lens = 0 state.span = 4
state.sunFrom = vector.create({sol}) state.sunLight = vector.create(1, 1, 1)
state.skyLight = vector.create(0.1, 0.1, 0.1) state.groundLight = state.skyLight
state.backdrop = vector.zero state.rebound = 0
{objeto}
end, step = function() end }}"""


class Quadro(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.pasta = Path(pasta.name)

    def comando(self, jogo, *args):
        # Os drivers deixam memória para o sistema recolher; o nosso código é conferido nos outros testes.
        ambiente = {**os.environ, "SDL_VIDEO_DRIVER": "offscreen", "ASAN_OPTIONS": "detect_leaks=0"}
        return {"args": [EXE, jogo, "--validate", "--silent", "--raw", "--size", TAMANHO, *map(str, args)], "env": ambiente,
                "text": True, "encoding": "utf8"}

    def roda(self, jogo, *args):
        r = subprocess.run(**self.comando(jogo, *args), capture_output=True, timeout=300)
        self.assertNotIn("Vulkan:", r.stderr)
        return r

    def foto(self, jogo, *args, nome="a.png"):
        r = self.roda(jogo, "--shot", self.pasta / nome, *args)
        self.assertEqual(r.returncode, 0, r.stderr)
        return self.pasta / nome

    def jogo(self, regras, componentes=COMPONENTES):
        """Uma pasta de jogo com estas regras e as imagens de luzes."""
        jogo = self.pasta / "palco"
        shutil.copytree(LUZES, jogo, dirs_exist_ok=True)
        (jogo / "components.luau").write_text(componentes, encoding="utf8")
        (jogo / "game.luau").write_text(regras, encoding="utf8")
        return jogo

    def palco(self, objeto, sol="0, 0, 1"):
        """Os pontos de uma cena simples, sem a curva de cor."""
        jogo = self.jogo(PALCO.format(objeto=objeto, sol=sol))
        return le_png(self.foto(jogo, "--headless", "--show", "surfaces"))[2]

    def quadros(self, objeto, passo, quantos, *args, campos=""):
        """O palco em movimento: passo roda a cada quadro. Devolve os pontos de cada imagem."""
        componentes = f"return {{ state = {{ thing = entity }}, {campos} }}"
        regras = PALCO.format(objeto=objeto, sol="0, 0, 1").replace("step = function() end", f"step = function() {passo} end")
        jogo = self.jogo(regras, componentes)
        pasta = self.pasta / "f"
        shutil.rmtree(pasta, ignore_errors=True)
        r = self.roda(jogo, "--headless", "--show", "surfaces", "--steps", quantos - 1, "--shots", pasta, *args)
        self.assertEqual(r.returncode, 0, r.stderr)
        return [le_png(pasta / f"{i:06}.png")[2] for i in range(quantos)]
