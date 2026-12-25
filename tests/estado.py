"""A mesma partida dá o mesmo resultado, e uma foto de qualquer quadro continua igual.

Cada foto é aberta em outro processo, com um script recém-carregado: o que o jogo guardar fora
do estado aparece como diferença.
"""
import shutil
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

EXE = Path(sys.argv.pop(1)).resolve()
SALTO = int(sys.argv.pop(1))  # 1 = foto de todo quadro; no modo lento, uma a cada tantas
JOGO = Path(__file__).resolve().parent / "jogos/barcos"
FITA = JOGO / "fita.jsonl"
QUADROS = 600
# Resumo do último quadro. É o mesmo no Linux e no Windows; muda se as regras do jogo de prova
# ou o formato da foto mudarem.
RESUMO = "f2ef06712ae12605"


def roda(jogo, *args):
    return subprocess.run([EXE, jogo, "--headless", *map(str, args)], capture_output=True, text=True,
                          encoding="utf8", timeout=120)


def resumos(jogo, *args):
    r = roda(jogo, "--tape", FITA, "--hashes", *args)
    assert r.returncode == 0, r.stderr
    return r.stdout.splitlines()


def diferenca(jogo, pasta, inteira, quadro):
    """Primeiro quadro em que a partida continuada difere da inteira, ou None."""
    foto = pasta / f"{quadro:06}.foto"
    continuada = resumos(jogo, "--load", foto)
    esperada = inteira[quadro:]
    assert len(continuada) == len(esperada), (quadro, len(continuada))
    return next((q for q, (a, b) in enumerate(zip(continuada, esperada), quadro) if a != b), None)


class Estado(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.pasta = Path(pasta.name)

    def jogo(self, regras=None, componentes=None):
        """Cópia do jogo de prova, com um dos arquivos trocado."""
        pasta = self.pasta / "jogo"
        shutil.copytree(JOGO, pasta, dirs_exist_ok=True)
        for nome, texto in (("game.luau", regras), ("components.luau", componentes)):
            if texto is not None:
                (pasta / nome).write_text(texto, encoding="utf8")
        return pasta

    def test_partida_repetida(self):
        partida = resumos(JOGO)
        self.assertEqual(len(partida), QUADROS + 1)
        self.assertEqual(partida, resumos(JOGO))
        self.assertEqual(partida[-1], f"{QUADROS} {RESUMO}")
        self.assertNotEqual(partida[-1], resumos(JOGO, "--seed", 2)[-1])

    def test_foto_de_todo_quadro_continua_igual(self):
        inteira = resumos(JOGO, "--photos", self.pasta)
        fotos = range(0, QUADROS + 1, SALTO)
        with ThreadPoolExecutor(4) as grupo:
            achadas = grupo.map(lambda q: diferenca(JOGO, self.pasta, inteira, q), fotos)
            self.assertEqual([(q, d) for q, d in zip(fotos, achadas) if d is not None], [])

    def test_estado_escondido_no_script_aparece(self):
        regras = (JOGO / "game.luau").read_text(encoding="utf8")
        regras = regras.replace("local names", "local count = 0\nlocal names", 1).replace(
            "\t\tshoot()\n", "\t\tshoot()\n\t\tcount += 1\n\t\tif count == 200 then state.score += 1 end\n", 1)
        jogo = self.jogo(regras)
        inteira = resumos(jogo, "--photos", self.pasta)
        self.assertEqual(diferenca(jogo, self.pasta, inteira, 100), 200)

    def test_foto_recusada(self):
        foto = self.pasta / "a.foto"
        self.assertEqual(roda(JOGO, "--steps", 5, "--save", foto).returncode, 0)
        dados = foto.read_bytes()
        outro = self.jogo(componentes=(JOGO / "components.luau").read_text(encoding="utf8").replace("wet", "damp"))
        virado = bytearray(dados)
        virado[len(dados) // 2] ^= 1
        for jogo, conteudo, trecho in ((JOGO, bytes(virado), "estragada"), (JOGO, dados[:10], "incompleta"),
                                       (JOGO, b"x" * 100, "não é uma foto"), (outro, dados, "mudaram")):
            with self.subTest(trecho):
                foto.write_bytes(conteudo)
                r = roda(jogo, "--steps", 9, "--load", foto)
                self.assertEqual(r.returncode, 1)
                self.assertIn(trecho, r.stderr)

    def test_erros_dizem_arquivo_e_linha(self):
        def passo(codigo):
            return f"return {{ step = function(input)\n{codigo}\nend }}"
        boat = 'local b = spawn("boat") '
        casos = {
            "local x = ": "game.luau:3: ",
            "scor = 1": "game.luau:2: variável global scor",
            "print(scor)": "game.luau:2: nome desconhecido: scor",
            "os.time()": "game.luau:2: nome desconhecido: os",
            "math.random()": "game.luau:2: ",
            boat + "b.hpp = 1": "game.luau:2: nenhum componente tem o campo hpp",
            boat + "b.at = vector.zero": "game.luau:2: o campo at é de body, que este objeto não tem",
            boat + "b.hp = '3'": "game.luau:2: hp é number; recebeu string",
            boat + "b.target.hp = 1": "game.luau:2: referência vazia",
            boat + "b.target = 3": "game.luau:2: target é entity; recebeu number",
            "spawn('boot')": "game.luau:2: componente desconhecido: boot",
            "state:destroy()": "game.luau:2: o objeto state existe",
            "while true do end": "game.luau:2: trabalho demais",
            "while true do pcall(function() while true do end end) end": "game.luau:2: trabalho demais",
            "local t = {} while true do t[#t + 1] = string.rep('x', 1e6) .. #t end": "not enough memory",
        }
        for codigo, trecho in casos.items():
            with self.subTest(codigo):
                r = roda(self.jogo(passo(codigo)), "--steps", 1)
                self.assertEqual(r.returncode, 1, r.stderr)
                self.assertIn(trecho, r.stderr)

    def test_objeto_destruido(self):
        self.jogo('return { step = function()\nif frame() == 0 then state.best = spawn("boat")\n'
                  'elseif frame() == 1 then state.best:destroy() state.best.hp = 9 state.score = #each("boat")\n'
                  'elseif frame() == 2 then assert(not state.best:alive()) assert(state.score == 0)\n'
                  'else state.best.hp = 1 end end }')
        r = roda(self.pasta / "jogo", "--steps", 4)
        self.assertIn("game.luau:5: este objeto já foi destruído", r.stderr)

    def test_componentes_errados(self):
        casos = {
            "return { a = { x = 1 }, b = { x = 2 } }": "o campo x está em a e em b",
            "return { a = { x = {} } }": "a.x: um campo começa com",
            "return { a = 1 }": "cada componente é um nome com uma tabela",
            "return 1": "return { ... }",
            "return { a = { x = nada } }": "components.luau:1: nome desconhecido: nada",
        }
        for texto, trecho in casos.items():
            with self.subTest(texto):
                r = roda(self.jogo(componentes=texto), "--steps", 1)
                self.assertEqual(r.returncode, 1)
                self.assertIn(trecho, r.stderr)

    def test_fita_errada(self):
        for linha, trecho in (('{"steps":0}', "steps precisa"), ("nada", "cada linha é um JSON"),
                              ('{"steps":1,"imput":{}}', "chave desconhecida: imput"),
                              ('{"steps":1,"input":{"a":"b"}}', "true, false ou número")):
            with self.subTest(linha):
                fita = self.pasta / "f.jsonl"
                fita.write_text('{"steps":1}\n' + linha + "\n", encoding="utf8")
                r = roda(JOGO, "--tape", fita)
                self.assertEqual(r.returncode, 1)
                self.assertIn("f.jsonl:2: ", r.stderr)
                self.assertIn(trecho, r.stderr)


if __name__ == "__main__":
    unittest.main()
