"""O caminho de quem faz um jogo pela linha de comando: criar, conferir e jogar por texto."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

EXE = Path(sys.argv.pop(1)).resolve()
IMAGENS = sys.argv.pop(1) == "imagens"
PRAZO = 800 if "ADAM_SEM_PLACA" in os.environ else 100  # a CI desenha pelo processador, e tudo demora mais


def adam(*args, entrada=""):
    r = subprocess.run([EXE, *map(str, args)], input=entrada, capture_output=True, text=True, encoding="utf8", timeout=PRAZO)
    return r.returncode, r.stdout, "".join(linha for linha in r.stderr.splitlines(True) if "radv is not" not in linha)


class Agente(unittest.TestCase):
    def setUp(self):
        dono = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(dono.cleanup)
        self.pasta = Path(dono.name) / "meu jogo"
        self.assertEqual(adam("--new", self.pasta)[0], 0)

    def pede(self, *pedidos, codigo=0):
        saida = adam(self.pasta, "--agent", entrada="".join(json.dumps(p) + "\n" for p in pedidos))
        self.assertEqual(saida[0], codigo, saida)
        return [json.loads(linha) for linha in saida[1].splitlines()]

    def troca(self, arquivo, de, para):
        texto = (self.pasta / arquivo).read_text(encoding="utf8")
        self.assertIn(de, texto)
        (self.pasta / arquivo).write_text(texto.replace(de, para), encoding="utf8")

    def test_o_projeto_novo_passa(self):
        mais = ["--shots", self.pasta.parent / "imagens", "--size", "320x180"] if IMAGENS else []
        codigo, saida, erro = adam(self.pasta, "--check", *mais)
        self.assertEqual((codigo, erro), (0, ""), saida)
        self.assertIn("certo  tapes/anda.jsonl: 120 quadros, 2 conferidos", saida)
        if IMAGENS:
            self.assertEqual(sorted(p.name for p in (self.pasta.parent / "imagens").iterdir()),
                             ["anda-1.png", "anda-2.png", "anda-3.png"])
        codigo, _, erro = adam("--new", self.pasta)
        self.assertEqual(codigo, 1)
        self.assertIn("a pasta já existe e não está vazia", erro)

    def test_a_conferencia_pega_o_erro(self):
        self.troca("components.luau", "rollSpeed = 4.0", "rollSpeed = 3.0")
        codigo, saida, erro = adam(self.pasta, "--check")
        self.assertEqual((codigo, erro), (1, "erro: uma falha\n"))
        self.assertIn("ERRO   tapes/anda.jsonl:2: state.ball.at.x é 2.99", saida)
        self.assertIn(", e não 4", saida)

    def test_um_botao_que_nao_existe_e_erro_sem_janela(self):
        texto = (self.pasta / "controls.luau").read_text(encoding="utf8")
        (self.pasta / "controls.luau").write_text(texto.replace("{", '{ page = { "Page Down" },', 1), encoding="utf8")
        for modo in (["--check"], ["--headless", "--steps", "2"]):
            codigo, saida, erro = adam(self.pasta, *modo)
            self.assertEqual(codigo, 1)
            self.assertIn("controls.luau: page: não conheço o botão Page Down", saida + erro)

    def test_a_conferencia_pega_o_que_esta_fora_do_estado(self):
        self.troca("components.luau", "rollSpeed = 4.0", "rollSpeed = 4.0, turns = 0")
        self.troca("game.luau", "return {\n", "local turns = {}\nreturn {\n")
        self.troca("game.luau", "local ball = state.ball\n", "local ball = state.ball\n\t\ttable.insert(turns, 1)\n\t\tball.turns = #turns\n")
        codigo, saida, _ = adam(self.pasta, "--check")
        self.assertEqual(codigo, 1)
        self.assertRegex(saida, "se repete diferente a partir do quadro|readonly")

    def test_a_conferencia_abre_as_cenas(self):
        cena = self.pasta / "fase/sala.scene.luau"
        cena.parent.mkdir()
        cena.write_text('return { objects = { { "look", model = "casa.glb" } } }', encoding="utf8")
        codigo, saida, _ = adam(self.pasta, "--check")
        self.assertEqual(codigo, 1)
        self.assertIn("ERRO   fase/sala.scene.luau: casa.glb: não consegui abrir", saida)
        self.troca("fase/sala.scene.luau", "casa.glb", "box")
        self.assertEqual(adam(self.pasta, "--check")[0], 0)

    def test_joga_por_texto(self):
        foto = self.pasta.parent / "a.foto"
        a, b, c, d = self.pede({"steps": 30, "input": {"steer": 1}, "get": ["state.ball.at", "state.ball.rollSpeed"]},
                               {"steps": 600, "input": {"steer": -1}, "until": {"state.ball.at.x": {"<": 0}}},
                               {"list": "rolls", "save": str(foto)},
                               {"get": ["state.ball"]})
        self.assertEqual((a["frame"], a["steps"], a["get"]["state.ball.rollSpeed"]), (30, 30, 4))
        self.assertAlmostEqual(a["get"]["state.ball.at"][0], 2, 5)
        self.assertTrue(b["reached"] and 30 <= b["steps"] <= 31, b)
        self.assertEqual([one["rollSpeed"] for one in c["list"]], [4])
        self.assertEqual(d["get"]["state.ball"], c["list"][0]["id"])
        self.assertGreater(foto.stat().st_size, 0)

    def test_um_pedido_errado_nao_derruba_a_partida(self):
        errados = [("{", "cada linha é um JSON"), ('{"step":1}', "chave desconhecida: step"),
                   ('{"steps":-1}', "steps precisa ser"), ('{"steps":1,"input":[]}', "input"),
                   ('{"get":["state.bal"]}', "não existe o campo bal"), ('{"get":["hero.at"]}', "não achei o objeto hero"),
                   ('{"get":["state.ball.at.w"]}', "se lê x, y ou z"), ('{"list":"nada"}', "não existe o componente nada"),
                   ('{"steps":9,"until":{"state.ball.at.x":{"~":1}}}', "não conheço a comparação ~")]
        codigo, saida, _ = adam(self.pasta, "--agent", entrada="\n".join(linha for linha, _ in errados) + '\n\n{"steps":2}\n')
        self.assertEqual(codigo, 0)
        *respostas, fim = [json.loads(linha) for linha in saida.splitlines()]
        self.assertEqual(len(respostas), len(errados))
        for (linha, trecho), resposta in zip(errados, respostas):
            self.assertIn(trecho, resposta["error"], linha)
        self.assertEqual(fim, {"frame": 2, "steps": 2})

    def test_um_nome_errado_nao_esconde_o_que_andou(self):
        resposta, = self.pede({"steps": 3, "get": ["state.bal", "state.ball.rollSpeed"]})
        self.assertIn("não existe o campo bal", resposta["error"])
        self.assertEqual((resposta["frame"], resposta["steps"], resposta["get"]), (3, 3, {"state.ball.rollSpeed": 4}))

    def test_um_erro_das_regras_termina_a_partida(self):
        self.troca("game.luau", "local ball = state.ball\n", "local ball = state.ball\n\t\tif frame() == 5 then error('caiu') end\n")
        resposta, = self.pede({"steps": 10}, {"steps": 1}, codigo=1)
        self.assertRegex(resposta["error"], r"game\.luau:\d+: .*caiu")


    def test_um_texto_chega_nas_regras(self):
        self.troca("components.luau", "ball = entity", 'ball = entity, name = ""')
        self.troca("game.luau", "local ball = state.ball\n", "local ball = state.ball\n\t\tif input.name then state.name = input.name end\n")
        resposta, = self.pede({"steps": 1, "input": {"name": "Bia é 10"}, "get": ["state.name"]})
        self.assertEqual(resposta["get"], {"state.name": "Bia é 10"})

    @unittest.skipUnless(IMAGENS, "pede uma placa")
    def test_o_agente_pede_uma_imagem(self):
        pedido = json.dumps({"steps": 40, "input": {"steer": 1}, "shot": str(self.pasta.parent / "a.png")})
        codigo, saida, erro = adam(self.pasta, "--agent", "--validate", "--size", "320x180", entrada=pedido)
        self.assertEqual((codigo, erro), (0, ""), saida)
        self.assertTrue((self.pasta.parent / "a.png").read_bytes().startswith(b"\x89PNG"))

    @unittest.skipUnless(IMAGENS, "pede uma placa")
    def test_a_legenda_aparece_so_para_quem_pede_e_some(self):
        self.troca("game.luau", "local ball = state.ball\n", "local ball = state.ball\n\t\tif input.on then state.captions = true end\n"
                   "\t\tif frame() == 1 then spawn('caption', { says = '[porta]', saysLeft = 0.5 }) end\n")

        def fotos(ligada):
            nomes = [self.pasta.parent / f"{ligada}{i}.png" for i in range(2)]
            self.pede({"steps": 1, "input": {"on": ligada}}, {"steps": 9, "shot": str(nomes[0])}, {"steps": 60, "shot": str(nomes[1])})
            return [nome.read_bytes() for nome in nomes]

        com, sem = fotos(True), fotos(False)
        self.assertNotEqual(com[0], sem[0])
        self.assertEqual(com[1], sem[1])

    @unittest.skipUnless(IMAGENS, "pede uma placa")
    def test_empacota_e_o_pacote_joga_sozinho(self):
        jogo, pacote = Path(__file__).resolve().parent / "jogos/sombreados", self.pasta.parent / "Maré Alta"
        pasta = self.pasta.parent / "sombreados"
        shutil.copytree(jogo, pasta, ignore=shutil.ignore_patterns(".adam"))
        (pasta / "tapes").mkdir()
        (pasta / "tapes/a.jsonl").write_text('{"steps":4}\n', encoding="utf8")
        codigo, _, erro = adam(pasta, "--pack", pacote, "--name", "Maré Alta")
        self.assertEqual((codigo, erro), (0, ""))
        self.assertEqual(sorted(p.name for p in pacote.iterdir()), ["Maré Alta", "criar atalho.sh", "jogo", "licencas.txt"])
        self.assertFalse((pacote / "jogo/tapes").exists())
        self.assertIn("SIL OPEN FONT LICENSE", (pacote / "licencas.txt").read_text(encoding="utf8"))
        # O atalho abre o jogo de qualquer pasta, e sai do menu quando pedido.
        dados = self.pasta.parent / "dados"
        for pedido, quantos in (([], 1), (["--remover"], 0)):
            subprocess.run([pacote / "criar atalho.sh", *pedido], check=True, capture_output=True,
                           env={**os.environ, "XDG_DATA_HOME": str(dados)})
            atalhos = list((dados / "applications").iterdir())
            self.assertEqual(len(atalhos), quantos)
            if atalhos:
                texto = atalhos[0].read_text(encoding="utf8")
                self.assertIn(f'Name=Maré Alta\nExec="{pacote / "Maré Alta"}"\n', texto)
        # As regras não vão em texto, e só o executável do jogo as abre.
        self.assertNotIn(b"start = function", (pacote / "jogo/game.luau").read_bytes())
        codigo, _, erro = adam(pacote / "jogo", "--headless", "--steps", "1")
        self.assertEqual(codigo, 1)
        self.assertIn("está compilado", erro)
        # Sem shaders.txt ao lado, o pacote não tem compilador: só abre porque os shaders já vão prontos.
        fotos = []
        for quem in ([pacote / "Maré Alta"], [EXE, pasta]):
            fotos.append(self.pasta.parent / f"{len(fotos)}.png")
            r = subprocess.run([*quem, "--headless", "--steps", "4", "--size", "320x180", "--shot", fotos[-1]],
                               capture_output=True, text=True, encoding="utf8", timeout=PRAZO)
            self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(fotos[0].read_bytes(), fotos[1].read_bytes())
        self.assertEqual(adam(pasta, "--pack", pacote)[0], 1)

    @unittest.skipUnless(IMAGENS, "pede uma placa")
    def test_o_inspetor_abre(self):
        codigo, _, erro = adam(self.pasta, "--headless", "--steps", "3", "--validate", "--inspect", "state",
                               "--shot", self.pasta.parent / "i.png")
        self.assertEqual((codigo, erro), (0, ""))


    @unittest.skipUnless(IMAGENS, "as telas precisam da placa")
    def test_mexe_nas_telas_como_quem_joga(self):
        self.pasta = Path(__file__).resolve().parent / "jogos/telas"
        tela, volume = ["state.screen"], ["state.volume"]
        r = self.pede({"steps": 2}, {"press": "down"}, {"steps": 1, "press": "down"}, {"steps": 2, "press": "confirm", "get": tela},
                      {"steps": 1, "press": "left"}, {"steps": 1, "get": volume}, {"steps": 1, "press": "sobe"},
                      {"steps": 1, "input": {"menu": True}}, {"steps": 1, "point": [640, 700], "get": tela},
                      {"steps": 1, "click": [300, 380]}, {"steps": 1, "get": tela}, {"steps": 1, "click": [300, 380]})
        self.assertIn("steps precisa ser 1 ou mais", r[1]["error"])
        self.assertEqual(r[3]["get"], {"state.screen": "options"})
        self.assertAlmostEqual(r[5]["get"]["state.volume"], 0.9)
        self.assertIn("press é up, down", r[6]["error"])
        self.assertEqual(r[8]["get"], {"state.screen": "menu"})
        self.assertEqual(r[10]["get"], {"state.screen": "game"})
        self.assertIn("não há tela aberta", r[11]["error"])


if __name__ == "__main__":
    unittest.main()
