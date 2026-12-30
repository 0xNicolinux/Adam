"""Mudar um arquivo com o jogo aberto troca a partida sem fechá-la. Roda com a janela sem tela do SDL."""
import json
import os
import queue
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

from malhas import malha

EXE = Path(sys.argv.pop(1)).resolve()
FOLGA = 40 if "ADAM_SEM_PLACA" in os.environ else 1  # a CI desenha pelo processador, e tudo demora mais
JOGOS = Path(__file__).resolve().parent / "jogos"

COMPONENTES = "return { state = { count = 0 } }"
REGRAS = """return { start = function()
state.eye = vector.create(0, 0, 10)
spawn("look", { image = "robo.png" })
spawn("look", { model = "peça.glb" })
spawn("look", { shader = "cor.slang" })
spawn("wave")
end, step = function()
state.count += 1
if state.count % 30 == 0 then print("PASSO", state.count) end
end }"""

SHADER = """#include "conta.slang"
void surface(inout Paint paint, Spot spot) { paint.glow = um(); }"""


def triangulo(lado):
    return malha([(0, 0, 0), (lado, 0, 0), (0, lado, 0)], [(0, 1, 2)])


class Recarga(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.jogo = Path(pasta.name) / "jogo"
        self.jogo.mkdir()
        shutil.copy(JOGOS / "luzes" / "robo.png", self.jogo)
        (self.jogo / "peça.glb").write_bytes(triangulo(1))
        self.grava("components.luau", COMPONENTES)
        self.grava("game.luau", REGRAS)
        self.grava("cor.slang", SHADER)
        self.grava("conta.slang", "float um() { return 1; }")
        shutil.copy(JOGOS / "mar/wave.luau", self.jogo)
        self.addCleanup(self.fecha)
        self.abre()

    def abre(self, marca="PASSO"):
        """Uma partida nova, já com os arquivos de agora."""
        ambiente = {**os.environ, "SDL_VIDEO_DRIVER": "offscreen", "ASAN_OPTIONS": "detect_leaks=0"}
        self.aberto = subprocess.Popen([EXE, self.jogo, "--validate", "--silent", "--size", "320x180",
                                        "--player", self.jogo.parent / "dados"], env=ambiente, text=True,
                                       encoding="utf8", stderr=subprocess.PIPE)
        self.linhas = queue.Queue()
        self.ouvinte = threading.Thread(target=self.escuta, args=(self.aberto.stderr, self.linhas), daemon=True)
        self.ouvinte.start()
        self.passo(marca)

    def reabre(self, marca="PASSO"):
        self.fecha()
        self.abre(marca)

    def escuta(self, saida, linhas):
        for linha in saida:
            linhas.put(linha.rstrip("\n"))
        linhas.put(None)

    def fecha(self):
        self.aberto.terminate()
        self.assertEqual(self.aberto.wait(timeout=60 * FOLGA), 0)
        self.ouvinte.join()
        self.aberto.stderr.close()

    def grava(self, nome, texto):
        (self.jogo / nome).write_text(texto, encoding="utf8")

    def ate(self, trecho):
        """Lê até uma linha com o trecho e a devolve."""
        prazo = time.monotonic() + 20 * FOLGA
        while True:
            linha = self.linhas.get(timeout=15 * FOLGA)
            self.assertLess(time.monotonic(), prazo, f"o jogo não disse {trecho!r}; por último: {linha!r}")
            self.assertIsNotNone(linha, f"o jogo fechou antes de dizer {trecho!r}")
            self.assertNotIn("Vulkan:", linha)
            if trecho in linha:
                return linha
            self.assertNotIn("erro:", linha)

    def passo(self, marca="PASSO"):
        return int(self.ate(marca).split()[-1])

    def espera_altura(self, certa):
        """Por até uns dez segundos."""
        vistas = []
        while certa not in vistas:
            vistas.append(self.passo("ALTURA"))
            self.assertLess(len(vistas), 20, vistas)

    def test_regras_novas_continuam_a_partida(self):
        antes = self.passo()
        self.grava("game.luau", REGRAS.replace("PASSO", "NOVO"))
        self.ate("mudou: game.luau")
        self.assertGreater(self.passo("NOVO"), antes)

    def test_erro_espera_o_conserto(self):
        while self.passo() < 90:
            pass
        self.grava("game.luau", REGRAS.replace("+= 1", "+= nada"))
        self.ate("game.luau:8")
        # O erro parou a partida no meio de um passo; o conserto volta até um segundo antes.
        self.grava("game.luau", REGRAS)
        self.ate("mudou: game.luau")
        self.assertGreater(self.passo(), 60)
        self.grava("game.luau", "isto não é um programa")
        self.ate("erro: game.luau:1")
        self.grava("game.luau", REGRAS)
        self.ate("mudou: game.luau")
        self.passo()

    def test_componentes_novos_continuam_a_partida(self):
        self.grava("components.luau", "return { bird = { wing = 2 }, state = { count = 0, more = 7 } }")
        self.ate("a partida segue")
        self.assertGreater(self.passo(), 30)
        self.grava("game.luau", REGRAS.replace('"PASSO"', '"MAIS", state.more, "PASSO"'))
        self.assertIn("MAIS 7", self.ate("MAIS"))

    def test_shader(self):
        # O arquivo incluído também conta, e um erro nele espera o conserto.
        self.grava("conta.slang", "float um() { return nada; }")
        self.ate("erro: conta.slang:1")
        self.grava("conta.slang", "float um() { return 2; }")
        self.ate("mudou: conta.slang")
        self.passo()

    def test_imagem(self):
        boa = (self.jogo / "robo.png").read_bytes()
        (self.jogo / "robo.png").write_bytes(boa[:100])
        self.ate("erro: robo.png")
        (self.jogo / "robo.png").write_bytes(boa)
        self.ate("mudou: robo.png")
        self.passo()
        (self.jogo / "robo.png").unlink()
        self.ate("erro: robo.png")
        (self.jogo / "robo.png").write_bytes(boa)
        self.ate("mudou: robo.png")
        self.passo()

    def test_telas(self):
        shutil.copy(JOGOS / "telas/LatoLatin-Regular.ttf", self.jogo)
        folha = "@font-face { font-family: Lato; src: LatoLatin-Regular.ttf; } body { font-family: Lato; }"
        tela = '<rml><head><link type="text/rcss" href="tela.rcss"/></head><body data-model="game">{}</body></rml>'
        self.grava("tela.rcss", folha)
        self.grava("tela.rml", tela.format("{{ state.count }}"))
        self.grava("game.luau", REGRAS.replace('spawn("wave")', 'spawn("wave") spawn("panel", { document = "tela.rml" })'))
        self.grava("components.luau", "return { state = { count = 0, more = 1 } }")
        self.reabre()  # a mesma partida continuaria sem a tela
        self.grava("tela.rml", tela.format("{{ state.nada }}"))
        self.assertIn("nada", self.ate("erro: "))
        self.grava("tela.rml", tela.format("{{ state.more }}"))
        self.ate("mudou: tela.rml")
        self.grava("tela.rcss", folha + "body { colour: red; }")
        self.assertIn("colour", self.ate("erro: "))
        self.grava("tela.rcss", folha + "body { color: red; }")
        self.ate("mudou: tela.rcss")
        self.grava("tela.rml", tela.format("[play]"))
        self.ate("mudou: tela.rml")
        (self.jogo / "texts").mkdir()
        self.grava("texts/pt.luau", 'return { jogar = "Jogar" }')
        self.assertIn("play", self.ate("erro: texts/pt.luau"))
        self.grava("texts/pt.luau", 'return { play = "Jogar" }')
        self.ate("mudou: texts/pt.luau")
        self.passo()

    def test_dados_de_quem_joga(self):
        self.fecha()
        self.grava("components.luau", 'return { state = { count = 0 }, kept = { best = 0, name = "" } }')
        self.grava("game.luau", REGRAS.replace("state.count += 1", """state.count += 1
state.best, state.name = math.max(state.best, state.count), "Maré" state.volume = 0.5
if state.count == 40 then state.quit = true end"""))
        self.abre()
        self.assertEqual(self.aberto.wait(timeout=30 * FOLGA), 0)  # as regras fecharam o jogo
        dados = json.loads((self.jogo.parent / "dados/player.json").read_text(encoding="utf8"))["fields"]
        self.assertEqual((dados["best"], dados["name"], dados["volume"]), (40, "Maré", 0.5))
        # Sem janela, os mesmos dados chegam às regras e os novos são guardados.
        self.grava("game.luau", "return { step = function() state.best += 1 end }")
        r = subprocess.run([EXE, self.jogo, "--headless", "--steps", "2", "--player", self.jogo.parent / "dados"])
        self.assertEqual(r.returncode, 0)
        dados = json.loads((self.jogo.parent / "dados/player.json").read_text(encoding="utf8"))["fields"]
        self.assertEqual((dados["best"], dados["name"]), (42, "Maré"))

    def test_modelo(self):
        (self.jogo / "peça.glb").write_bytes(triangulo(1)[:90])
        self.ate("erro: peça.glb")
        (self.jogo / "peça.glb").write_bytes(triangulo(2))
        self.ate("mudou: peça.glb")
        self.passo()

    def test_modelo_da_fisica(self):
        # Um piso que só a física usa: subir o arquivo levanta a bola que está nele.
        def piso(altura):
            pontos = [(-5, altura, -5), (-5, altura, 5), (5, altura, 5), (5, altura, -5)]
            return malha(pontos, [(0, 1, 2), (0, 2, 3)])

        (self.jogo / "piso.glb").write_bytes(piso(0))
        self.grava("components.luau", COMPONENTES.replace("count = 0", "count = 0, ball = entity"))
        self.grava("game.luau", """return { start = function()
        spawn("body", { kind = "fixed", shape = "mesh", solid = "piso.glb" })
        state.ball = spawn("body", { shape = "sphere", at = vector.create(0, 1, 0) })
        end, step = function()
        if frame() % 30 == 0 then print("ALTURA", math.round(state.ball.at.y * 10)) end
        end }""")
        self.reabre("ALTURA")
        self.espera_altura(5)
        (self.jogo / "piso.glb").write_bytes(piso(0.3))
        self.ate("mudou: piso.glb")
        self.espera_altura(8)

    def test_cena_e_mapa(self):
        mapa = """return { image = "robo.png", cell = 8, key = { ["#"] = { 0, 0 } }, rows = { "%s" } }"""
        cena = """return { objects = { { "look", "body", model = "chão.map.luau", kind = "fixed", shape = "mesh",
            solid = "chão.map.luau" }, { "body", called = "ball", shape = "sphere", at = vector.create(0.5, %s, 0) } } }"""
        self.grava("chão.map.luau", mapa % "#")
        self.grava("a.scene.luau", cena % 1.5)
        self.grava("components.luau", COMPONENTES.replace("count = 0", "count = 0, more = 1"))
        self.grava("game.luau", """return { start = function() state.eye = vector.create(0, 0, 10)
        scenes.open("a.scene.luau") end, step = function()
        if frame() % 30 == 0 then print("ALTURA", math.round(scenes.find("ball").at.y * 10)) end
        end }""")
        self.reabre("ALTURA")
        self.espera_altura(15)
        self.grava("chão.map.luau", mapa % "#z")
        self.assertIn("coluna 2", self.ate("erro: chão.map.luau"))
        # Duas linhas: o chão sobe um metro.
        self.grava("chão.map.luau", (mapa % "#").replace('{ "#" }', '{ "#", "#" }'))
        self.ate("mudou: chão.map.luau")
        # A cena recomeça com o que o arquivo diz agora: a bola cai de novo, no chão novo.
        self.grava("a.scene.luau", cena % 4)
        self.ate("mudou: a.scene.luau")
        self.espera_altura(25)
        # A imagem é dele: mudá-la refaz o mapa.
        boa = (self.jogo / "robo.png").read_bytes()
        (self.jogo / "robo.png").write_bytes(boa[:100])
        self.ate("erro: robo.png")
        (self.jogo / "robo.png").write_bytes(boa)
        self.ate("mudou: chão.map.luau")
        self.espera_altura(25)

    def test_onda(self):
        onda = (self.jogo / "wave.luau").read_text(encoding="utf8")
        self.grava("wave.luau", "return {}")
        self.ate("erro: wave.luau")
        self.grava("wave.luau", onda + "\n")
        self.ate("mudou: wave.luau")
        self.passo()


if __name__ == "__main__":
    unittest.main()
