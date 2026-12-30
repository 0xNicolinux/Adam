"""Um menu inteiro, do título ao fim da partida, só com o controle. Roda com a janela sem tela do SDL."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

EXE = Path(sys.argv.pop(1)).resolve()
# A CI desenha pelo processador: tudo demora mais, e o tamanho interno cai à metade.
SEM_PLACA = "ADAM_SEM_PLACA" in os.environ
FOLGA, LEVE = (8, ["--scale", "50"]) if SEM_PLACA else (1, [])
JOGO = Path(__file__).resolve().parent / "jogos/telas"


class Menu(unittest.TestCase):
    def joga(self, *toques):
        """As telas por que passou e os dados que ficaram guardados."""
        with tempfile.TemporaryDirectory(dir=EXE.parent) as pasta:
            r = subprocess.run([EXE, JOGO, "--validate", "--silent", "--size", "1280x720", *LEVE, "--player", pasta,
                                "--", *toques], env={**os.environ, "SDL_VIDEO_DRIVER": "offscreen",
                                                     "ASAN_OPTIONS": "detect_leaks=0"},
                               capture_output=True, text=True, encoding="utf8", timeout=60 * FOLGA)
            self.assertEqual(r.returncode, 0, r.stderr)
            telas = [linha.split()[-1] for linha in r.stderr.splitlines() if linha.startswith("TELA")]
            return telas, json.loads((Path(pasta) / "player.json").read_text(encoding="utf8"))["fields"]

    def test_so_com_o_controle(self):
        opcoes = ["dpdown", "a", "dpleft", "dpleft", "dpdown", "dpright", "dpdown", "a", "dpdown", "a", "dpdown", "a"]
        partida = ["a", "a", "a", "start", "a", "a", "+3000"]
        telas, dados = self.joga(*opcoes, *partida, "dpdown", "a", "dpdown", "dpdown", "a")
        self.assertEqual(telas, ["menu", "options", "menu", "game", "pause", "game", "end", "menu"])
        self.assertAlmostEqual(dados["volume"], 0.8)
        self.assertAlmostEqual(dados["textSize"], 1.2)
        self.assertEqual(dados["language"], "en")
        # O toque que abre ou fecha uma tela não é um pulo: só contam os três dados na partida.
        self.assertEqual((dados["vibration"], dados["best"]), (0, 30))

    def test_com_o_mouse(self):
        telas, dados = self.joga("@330,446", "+200", "b", "@330,511")
        self.assertEqual(telas, ["menu", "options", "menu"])
        self.assertEqual(dados["volume"], 1)


class Escrita(unittest.TestCase):
    """Um campo de texto, a roda e o inspetor, com um teclado de mentira."""

    def joga(self, *toques):
        with tempfile.TemporaryDirectory(dir=EXE.parent) as dono:
            jogo = Path(dono) / "jogo"
            jogo.mkdir()
            (jogo / "components.luau").write_text(
                'return { state = { name = "", jumps = 0, turns = 0 } }', encoding="utf8")
            (jogo / "controls.luau").write_text(
                'return { jump = { "Space" }, zoom = { "mouse:wheelup" }, leave = { "Escape" } }', encoding="utf8")
            (jogo / "game.luau").write_text("""return {
	start = function() spawn("panel", { document = "name.rml", grabs = true }) end,
	step = function(input)
		if input.name then state.name = input.name end
		if input.jump then state.jumps += 1 end
		if input.zoom then state.turns += 1 end
		if input.close then for _, one in each("panel") do one:destroy() end end
		if input.leave then print("FIM", state.name, state.jumps, state.turns) state.quit = true end
	end,
}""", encoding="utf8")
            (jogo / "name.rml").write_text("""<rml><head><style>input { position: absolute; left: 100dp; top: 100dp; height: 40dp; } button { position: absolute; left: 100dp; top: 200dp; width: 100dp; height: 40dp; }</style></head>
<body data-model="game"><input id="name" type="text" data-event-change="send('name', ev.value)"/>
<button data-event-click="send('close')">ok</button></body></rml>""", encoding="utf8")
            r = subprocess.run([EXE, jogo, "--validate", "--silent", "--size", "1440x1080", *LEVE, "--player", dono, "--", *toques],
                               env={**os.environ, "SDL_VIDEO_DRIVER": "offscreen", "ASAN_OPTIONS": "detect_leaks=0"},
                               capture_output=True, text=True, encoding="utf8", timeout=60 * FOLGA)
            self.assertEqual(r.returncode, 0, r.stderr)
            return next(linha.split("\t") if "\t" in linha else linha.split(" ")
                        for linha in r.stderr.splitlines() if linha.startswith("FIM"))[1:]

    def test_o_que_se_escreve_chega_como_texto(self):
        # As teclas de quem escreve não pulam, e "10" continua sendo o texto que é.
        campo = ["@150,120", "text:Bia", "key:Space", "key:Backspace", "key:Backspace", "key:Backspace", "text:10"]
        self.assertEqual(self.joga(*campo, "key:Escape"), ["10", "0", "0"])
        self.assertEqual(self.joga(*campo, "key:Left", "text:é", "key:Escape"), ["1é0", "0", "0"])

    def test_a_pausa_do_inspetor_para_a_partida(self):
        # O campo tem o foco assim que a tela abre; sem ela, a barra e a roda são do jogo.
        fecha = ["key:Down", "key:Return", "+100"]
        self.assertEqual(self.joga(*fecha, "key:Space", "wheel:1", "key:Space", "key:Escape"), ["", "2", "1"])
        self.assertEqual(self.joga(*fecha, "key:F1", "key:F2", "key:Space", "wheel:1", "key:F2", "key:Space", "key:Escape"),
                         ["", "1", "0"])

    def test_escolher_no_inspetor_nao_para_a_partida(self):
        # Cada objeto tem outro tanto de campos, e o filtro esvazia a lista: as linhas que somem não são um erro.
        escolhe = [f"@200,{y}" for y in range(400, 620, 20)]
        filtra = [toque for y in range(380, 480, 25) for toque in (f"@200,{y}", "text:zz")]
        self.assertEqual(self.joga("key:Down", "key:Return", "+100", "key:F1", "+200", *escolhe, *filtra, "+200",
                                   "@1000,600", "key:F1", "key:Space", "key:Escape"), ["", "1", "0"])


if __name__ == "__main__":
    unittest.main()
