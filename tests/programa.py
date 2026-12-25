"""O executável responde à linha de comando, com código de saída e canal certos."""
import subprocess
import sys

exe, versao = sys.argv[1:3]


def roda(*args):
    r = subprocess.run([exe, *args], capture_output=True, text=True, encoding="utf8", timeout=20)
    return r.returncode, r.stdout, r.stderr


assert roda("--version") == (0, f"adam {versao}\n", "")
assert roda("--help")[1] == roda()[1] != ""
for args, trecho in ((["--nada"], "opção desconhecida: --nada"), (["--help", "x"], "argumento a mais: x")):
    codigo, saida, erro = roda(*args)
    assert (codigo, saida) == (2, "") and trecho in erro, (codigo, saida, erro)
