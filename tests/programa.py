"""O executável responde à linha de comando, com código de saída e canal certos."""
import subprocess
import sys
import tempfile
from pathlib import Path

exe, versao = sys.argv[1:3]


def roda(*args):
    r = subprocess.run([exe, *args], capture_output=True, text=True, encoding="utf8", timeout=20)
    return r.returncode, r.stdout, r.stderr


assert roda("--version") == (0, f"adam {versao}\n", "")
assert roda("--help")[1] == roda()[1] != ""
for args, trecho in ((["--nada"], "opção desconhecida: --nada"),
                     (["a", "b", "--headless"], "argumento a mais: b"),
                     (["a", "--size", "10"], "--size pede largura e altura"),
                     (["a", "--show", "x"], "--show aceita"),
                     (["--headless"], "falta a pasta do jogo"),
                     (["a", "--headless", "--steps"], "falta o valor de --steps"),
                     (["a", "--headless", "--steps", "3x"], "--steps pede um número inteiro; recebeu 3x")):
    codigo, saida, erro = roda(*args)
    assert (codigo, saida) == (2, "") and trecho in erro, (codigo, saida, erro)
codigo, saida, erro = roda("não-existe", "--headless")
assert (codigo, saida, erro) == (1, "", "erro: components.luau: não consegui abrir\n"), (codigo, saida, erro)


# require: outro arquivo das regras roda uma vez, e um erro nele diz onde está.
MODULO = """local module = { size = 3 }
function module.grow(by) state.count += by * module.size end
return module"""


def joga(partes, passo):
    with tempfile.TemporaryDirectory() as pasta:
        arquivos = {"components": "return { state = { count = 0 } }",
                    "game": f"local plant = require('rules/plant') return {{ step = function() {passo} end }}", **partes}
        for nome, texto in arquivos.items():
            arquivo = Path(pasta) / f"{nome}.luau"
            arquivo.parent.mkdir(exist_ok=True)
            arquivo.write_text(texto, encoding="utf8")
        return roda(pasta, "--headless", "--steps", "2")


mesmo = "assert(require('rules/plant') == plant) plant.grow(2) print(state.count)"
assert joga({"rules/plant": MODULO}, mesmo) == (0, "", "6\n12\n")
for partes, passo, trecho in (
        ({}, "", "game.luau:1: rules/plant.luau: não consegui abrir"),
        ({"rules/plant": "return 3"}, "", "rules/plant.luau precisa terminar com return { ... }"),
        ({"rules/plant": "local a = 1\nlocal = 2"}, "", "erro: rules/plant.luau:2: "),
        ({"rules/plant": "local a = 1\nreturn { b = c }"}, "", "nome desconhecido: c"),
        ({"rules/plant": "require('game2') return {}", "game2": "require('rules/plant') return {}"}, "", "pedem um ao outro"),
        ({"rules/plant": MODULO}, "plant.size = 4", "erro: game.luau:1: "),
        ({"rules/plant": MODULO}, "require('../a')", "precisa estar na pasta do jogo")):
    codigo, saida, erro = joga(partes, passo)
    assert codigo == 1 and trecho in erro, (codigo, saida, erro)
