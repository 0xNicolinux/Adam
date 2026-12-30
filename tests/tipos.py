"""Os tipos que a Adam escreve para o editor aceitam o que os jogos fazem e apontam o que está errado."""
import shutil
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

EXE, CONFERE = (Path(sys.argv.pop(1)).resolve() for _ in range(2))
JOGOS = Path(__file__).resolve().parent / "jogos"


class Tipos(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.pasta = Path(pasta.name)

    def confere(self, jogo):
        r = subprocess.run([EXE, jogo, "--check"], capture_output=True, text=True, encoding="utf8")
        self.assertTrue((jogo / ".adam/types.d.lua").exists(), r.stdout + r.stderr)
        return subprocess.run([CONFERE, jogo / ".adam/types.d.lua", jogo / "game.luau"], capture_output=True, text=True,
                              encoding="utf8").stdout

    def test_projeto_novo(self):
        jogo = self.pasta / "novo"
        r = subprocess.run([EXE, jogo, "--new"], capture_output=True, text=True, encoding="utf8")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.confere(jogo), "")
        self.assertIn("steer: number?", (jogo / ".adam/types.d.lua").read_text(encoding="utf8"))
        bom = (jogo / "game.luau").read_text(encoding="utf8")
        for certo, errado, trecho in (("ball.rollSpeed", "ball.rolSpeed", "rolSpeed"),
                                      ('model = "sphere"', "model = 3", "number"),
                                      ('spawn("look", "rolls"', 'spawn("look", "rols"', "rols"),
                                      ("input.steer or 0", 'input.steer or ""', "string")):
            with self.subTest(errado):
                self.assertIn(certo, bom)
                (jogo / "game.luau").write_text(bom.replace(certo, errado), encoding="utf8")
                self.assertIn(trecho, self.confere(jogo))

    def test_jogos_de_prova(self):
        def prova(nome):
            jogo = self.pasta / nome
            shutil.copytree(JOGOS / nome, jogo)
            # No modo estrito, uma função sem os tipos dos parâmetros já é reprovada pelo próprio Luau.
            regras = (jogo / "game.luau").read_text(encoding="utf8").replace("--!strict", "")
            (jogo / "game.luau").write_text(regras, encoding="utf8")
            return self.confere(jogo)
        nomes = sorted(p.name for p in JOGOS.iterdir())
        with ThreadPoolExecutor(6) as grupo:
            self.assertEqual({n: e for n, e in zip(nomes, grupo.map(prova, nomes)) if e}, {})


if __name__ == "__main__":
    unittest.main()
