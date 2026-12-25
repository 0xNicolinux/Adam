"""O executável responde à linha de comando, com código de saída e canal certos."""
import subprocess
import sys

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
