"""O som de uma partida, gravado sem dispositivo, sai sempre igual e no lugar certo."""
import math
import struct
import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path

EXE = Path(sys.argv.pop(1)).resolve()

COMPONENTES = "return { state = { hum = entity } }"
REGRAS = """return { start = function()
state.lens = 40 state.eye = vector.create(0, 0, 0) state.toward = vector.create(0, 0, -1)
end, step = function()
if frame() == 30 then play("bip.wav", { at = vector.create(5, 0, -1), earshot = 40 }) end
if frame() == 60 then state.hum = spawn("sound", { audio = "bip.wav", loudness = 0.5 }) end
if frame() == 120 then state.hum:destroy() end
end }"""


def bip():
    amostras = [round(12000 * math.sin(i * 0.05)) for i in range(4800)]
    return struct.pack(f"<{len(amostras)}h", *amostras)


class Som(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.jogo = Path(pasta.name)
        with wave.open(str(self.jogo / "bip.wav"), "wb") as arquivo:
            arquivo.setparams((1, 2, 48000, 0, "NONE", ""))
            arquivo.writeframes(bip())
        (self.jogo / "components.luau").write_text(COMPONENTES, encoding="utf8")
        (self.jogo / "game.luau").write_text(REGRAS, encoding="utf8")

    def grava(self, nome, regras=None):
        if regras:
            (self.jogo / "game.luau").write_text(regras, encoding="utf8")
        return subprocess.run([EXE, self.jogo, "--headless", "--steps", "180", "--sound", self.jogo / nome],
                              capture_output=True, text=True, encoding="utf8", timeout=60)

    def picos(self, nome):
        """O mais alto de cada passo, à esquerda e à direita."""
        with wave.open(str(self.jogo / nome)) as arquivo:
            self.assertEqual(arquivo.getparams()[:4], (2, 2, 48000, 180 * 800))
            dados = struct.unpack(f"<{180 * 1600}h", arquivo.readframes(180 * 800))
        return [tuple(max(abs(v) for v in dados[p * 1600 + lado:(p + 1) * 1600:2]) for lado in (0, 1))
                for p in range(180)]

    def test_partida(self):
        self.assertEqual(self.grava("a.wav").stderr, "")
        self.grava("b.wav")
        self.assertEqual((self.jogo / "a.wav").read_bytes(), (self.jogo / "b.wav").read_bytes())
        picos = self.picos("a.wav")
        self.assertEqual(max(max(p) for p in picos[:30]), 0)
        # O bip solto veio da direita e durou um décimo de segundo.
        self.assertGreater(picos[32][1], picos[32][0] * 3)
        self.assertEqual(max(max(p) for p in picos[40:60]), 0)
        # O que dura toca enquanto o objeto existe, e sai aos poucos.
        self.assertGreater(min(p[0] for p in picos[75:120]), 5000)
        self.assertEqual(max(max(p) for p in picos[130:]), 0)

    def test_erros(self):
        for regras, erro in (('play("nada.wav")', "erro: nada.wav: não consegui abrir"),
                             ('play("game.luau")', "erro: game.luau: não é um som WAV, FLAC ou MP3"),
                             ('play("bip.wav", { channel = "x" })', "erro: bip.wav: channel é effects"),
                             ('play("bip.wav", { lodness = 1 })', "play aceita loudness")):
            with self.subTest(regras):
                r = self.grava("c.wav", f"return {{ step = function() {regras} end }}")
                self.assertEqual(r.returncode, 1)
                self.assertIn(erro, r.stderr)


if __name__ == "__main__":
    unittest.main()
