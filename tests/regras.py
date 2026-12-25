"""Planta um erro de cada regra em uma árvore pequena e exige que ele seja reprovado."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from regras import confere  # noqa: E402

CAMADAS = """
[modulos]
base = []
gpu = ["base"]
render = ["base", "gpu"]
[bibliotecas]
"vulkan/" = ["gpu"]
[limites]
linhas_por_arquivo = 20
[excecoes]
"""
CMAKE = "adam_modulo(base a.cpp)\nadam_modulo(gpu a.cpp DEPENDE base)\nadam_modulo(render a.cpp DEPENDE base gpu)\n"
DEP = "FetchContent_Declare(lib\n  URL https://x/v1.2.tar.gz\n  URL_HASH SHA256=" + "a" * 64 + ")\n"
FICHA = "# lib\n\n- Versão: 1.2\n- Licença: MIT\n- Motivo: teste\n"


class Regras(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory()
        self.addCleanup(pasta.cleanup)
        self.raiz = Path(pasta.name)
        self.grava("camadas.toml", CAMADAS)
        self.grava("src/CMakeLists.txt", CMAKE)
        self.grava("src/base/a.cpp", '#include <vector>\n#include "base/a.hpp"\n')
        self.grava("src/gpu/a.cpp", '#include <vulkan/vulkan.h>\n#include "base/a.hpp"\n')
        self.grava("src/render/a.cpp", "// TODO(nicolas): sombra\n")
        self.grava("cmake/dependencias.cmake", DEP)
        self.grava("docs/decisoes/dep-lib.md", FICHA)

    def grava(self, nome, conteudo):
        path = self.raiz / nome
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(conteudo, encoding="utf8")

    def reprova(self, trecho, **opcoes):
        erros = confere(self.raiz, **opcoes)
        self.assertEqual(len(erros), 1, erros)
        self.assertIn(trecho, erros[0])

    def test_arvore_certa(self):
        self.assertEqual(confere(self.raiz), [])

    def test_modulo_proibido(self):
        self.grava("src/base/a.cpp", '\n#include "gpu/a.hpp"\n')
        self.reprova("src/base/a.cpp:2: base não pode incluir gpu")

    def test_include_sem_modulo(self):
        self.grava("src/base/a.cpp", '#include "a.hpp"\n')
        self.reprova("módulo/arquivo.hpp")

    def test_vulkan_fora_da_gpu(self):
        self.grava("src/render/a.cpp", "#include <vulkan/vulkan.h>\n")
        self.reprova("render não pode incluir <vulkan/vulkan.h>")

    def test_biblioteca_sem_registro(self):
        self.grava("src/base/a.cpp", "#include <png.h>\n")
        self.reprova("não está em [bibliotecas]")

    def test_ciclo(self):
        self.grava("camadas.toml", CAMADAS.replace("base = []", 'base = ["render"]'))
        self.reprova("ciclo entre módulos: base → render → base")

    def test_pasta_desconhecida(self):
        self.grava("src/CMakeLists.txt", CMAKE + "adam_modulo(extra a.cpp)\n")
        self.reprova("extra não está em camadas.toml")

    def test_cmake_proibido(self):
        self.grava("src/CMakeLists.txt", CMAKE.replace("adam_modulo(base a.cpp)", "adam_modulo(base a.cpp DEPENDE gpu)"))
        self.reprova("base não pode depender de gpu")

    def test_ligacao_direta(self):
        self.grava("src/CMakeLists.txt", CMAKE + "target_link_libraries(base PUBLIC gpu)\n")
        self.reprova("não com target_link_libraries")

    def test_arquivo_grande(self):
        self.grava("src/base/a.cpp", "\n" * 21)
        self.reprova("21 linhas; o limite é 20")

    def test_excecao_explicada(self):
        self.grava("src/base/a.cpp", "\n" * 21)
        self.grava("camadas.toml", CAMADAS + '"src/base/a.cpp" = "docs/decisoes/tabela.md"\n')
        self.reprova("precisa de um arquivo em docs/decisoes/")
        self.grava("docs/decisoes/tabela.md", "Tabela gerada.\n")
        self.assertEqual(confere(self.raiz), [])

    def test_nomes_de_codigo_antigo(self):
        for nome in ("legacyDraw", "draw_old", "draw_v2", "save_compat"):
            with self.subTest(nome):
                self.grava("src/base/a.cpp", f"void {nome}();\n")
                self.reprova("nome de código antigo")

    def test_todo_sem_dono(self):
        self.grava("src/base/a.cpp", "// TODO: depois\n")
        self.reprova("TODO sem dono")

    def test_dependencia_sem_hash(self):
        self.grava("cmake/dependencias.cmake", DEP.replace("URL_HASH SHA256=", "# "))
        self.reprova("sem URL_HASH")

    def test_dependencia_sem_ficha(self):
        (self.raiz / "docs/decisoes/dep-lib.md").unlink()
        self.reprova("sem docs/decisoes/dep-lib.md")

    def test_dependencia_sem_licenca(self):
        self.grava("docs/decisoes/dep-lib.md", FICHA.replace("- Licença: MIT\n", ""))
        self.reprova("falta a linha “- Licença")

    def test_dependencia_com_versao_errada(self):
        self.grava("docs/decisoes/dep-lib.md", FICHA.replace("1.2", "1.3"))
        self.reprova("a versão não é a de")

    def test_leitor_sem_fuzzing(self):
        self.grava("src/base/mesh_reader.cpp", "\n")
        self.reprova("leitor sem tests/fuzz/mesh_reader.cpp")

    def test_passada_sem_referencia(self):
        self.grava("src/render/passes/sky.cpp", "\n")
        self.reprova("passada sem tests/imagens/sky.png")

    def test_limite_mudou_junto_com_codigo(self):
        def git(*args):
            subprocess.run(["git", "-C", self.raiz, "-c", "user.name=t", "-c", "user.email=t@t",
                            "-c", "commit.gpgsign=false", *args], check=True, capture_output=True)
        git("init", "-q")
        git("add", ".")
        git("commit", "-qm", "base")
        git("tag", "inicio")
        self.grava("camadas.toml", CAMADAS + "\n")
        git("commit", "-qam", "só o limite")
        self.assertEqual(confere(self.raiz, desde="inicio"), [])
        self.grava("camadas.toml", CAMADAS + "\n\n")
        self.grava("src/base/a.cpp", "\n")
        git("commit", "-qam", "os dois")
        self.reprova("muda camadas.toml junto com src/", desde="inicio")


if __name__ == "__main__":
    unittest.main()
