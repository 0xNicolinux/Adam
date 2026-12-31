"""A abertura da Adam: cobre o jogo, não ouve botão nenhum e entrega a partida."""
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path

from malhas import le_png

EXE, CONTROLE = (Path(sys.argv.pop(1)).resolve() for _ in range(2))
FIM = 420  # Opening::whole

COMPONENTES = "return { state = { jumps = 0 } }"
CONTROLES = 'return { jump = { "Space" }, leave = { "Return" } }'
REGRAS = """return { start = function() state.backdrop = vector.create(0, 1, 0) end, step = function(input)
if input.jump then state.jumps += 1 end
if input.leave then print("FIM", state.jumps) state.quit = true end
end }"""


class Abertura(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.jogo = Path(pasta.name) / "jogo"
        self.jogo.mkdir()
        for nome, texto in (("components", COMPONENTES), ("controls", CONTROLES), ("game", REGRAS)):
            (self.jogo / f"{nome}.luau").write_text(texto, encoding="utf8")

    def roda(self, exe, *args):
        r = subprocess.run([exe, self.jogo, "--validate", "--raw", "--size", "480x270", *map(str, args)],
                           env={**os.environ, "SDL_VIDEO_DRIVER": "offscreen", "ASAN_OPTIONS": "detect_leaks=0"},
                           capture_output=True, text=True, encoding="utf8", timeout=200)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertNotIn("Vulkan:", r.stderr)
        return r.stderr

    def test_cobre_o_jogo_e_depois_o_mostra(self):
        def pontos(quadro):
            foto = self.jogo.parent / f"{quadro}.png"
            self.roda(EXE, "--headless", "--opening", quadro, "--shot", foto)
            linhas = le_png(foto)[2]
            return [linhas[y][x] for x, y in ((3, 3), (240, 135))]

        def verde(ponto):
            return ponto[1] > ponto[0] + 60 and ponto[1] > ponto[2] + 60

        self.assertEqual([verde(p) for p in pontos(30)], [False, False])
        self.assertEqual([verde(p) for p in pontos(406)], [False, True])  # já se vê o jogo pela mordida
        self.assertEqual([verde(p) for p in pontos(FIM)], [True, True])

    def test_o_som_acompanha(self):
        som = self.jogo.parent / "a.wav"
        self.roda(EXE, "--headless", "--opening", FIM, "--sound", som)
        with wave.open(str(som)) as arquivo:
            self.assertEqual(arquivo.getnframes(), FIM * 800)
            dados = struct.unpack(f"<{FIM * 1600}h", arquivo.readframes(FIM * 800))
        picos = [max(map(abs, dados[q * 1600:(q + 1) * 1600])) for q in range(FIM)]
        self.assertGreater(picos[244], 12000)  # a mordida, no quadro dela
        self.assertLess(max(picos[232:244]), picos[244] / 2)

    def test_nenhum_botao_a_pula_nem_chega_ao_jogo(self):
        # Espaço, Enter e Esc enquanto ela passa; o jogo só ouve os toques que vêm depois, e o Enter o fecha.
        toques = ["key:Space", "key:Return", "key:Escape", "key:Space", "key:Escape", "+7400", "key:Space", "key:Return"]
        fim = self.roda(CONTROLE, "--silent", "--opening", 1, "--player", self.jogo.parent, "--", *toques)
        self.assertIn("FIM\t1", fim.replace(" ", "\t"))


if __name__ == "__main__":
    unittest.main()
