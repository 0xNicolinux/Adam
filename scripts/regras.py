"""Regras de organização da engine. Sai com 1 e lista cada quebra.

    python3 scripts/regras.py [raiz] [--desde REF]

--desde confere também se, nos commits depois de REF, os arquivos protegidos
(camadas, limites, imagens de referência e as próprias regras) mudaram sozinhos.
"""
import argparse
import re
import subprocess
import sys
import tomllib
from pathlib import Path

CODIGO = {".cpp", ".hpp", ".c", ".h", ".slang", ".luau"}
INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.M)
RESTOS = re.compile(r"legacy|legado|[a-z0-9]_(?:old|compat|antig[oa])\b|[a-z0-9]_v[2-9]\b", re.I)
TODO = re.compile(r"\b(?:TODO|FIXME)\b(?!\([^)\s]+\):)")
MODULO = re.compile(r"adam_modulo\(\s*(\w+)([^)]*)\)", re.S)
DEPENDENCIA = re.compile(r"FetchContent_Declare\(\s*(\w+)(.*?)\)", re.S)
PROTEGIDOS = ("camadas.toml", ".clang-tidy", "scripts/regras.py", "tests/imagens/")


def texto(path):
    return path.read_text(encoding="utf8")


def arquivos(raiz, *pastas):
    for pasta in pastas:
        yield from sorted(p for p in (raiz / pasta).rglob("*") if p.is_file() and p.suffix in CODIGO)


def ciclo(modulos):
    """Primeiro ciclo entre os módulos, ou None."""
    prontos = set()

    def visita(nome, caminho):
        if nome in caminho:
            return [*caminho[caminho.index(nome):], nome]
        if nome in prontos:
            return None
        for dep in modulos.get(nome, []):
            if achado := visita(dep, [*caminho, nome]):
                return achado
        prontos.add(nome)
        return None

    return next((c for nome in modulos if (c := visita(nome, []))), None)


def confere_camadas(modulos):
    for nome, deps in modulos.items():
        for dep in deps:
            if dep not in modulos:
                yield f"camadas.toml: {nome} depende de {dep}, que não existe"
    if achado := ciclo(modulos):
        yield f"camadas.toml: ciclo entre módulos: {' → '.join(achado)}"


def erro_include(modulo, tipo, alvo, camadas):
    if tipo == '"':
        dono = alvo.split("/")[0]
        if "/" not in alvo or dono not in camadas["modulos"]:
            return f'escreva "módulo/arquivo.hpp", com um módulo de camadas.toml, e não "{alvo}"'
        if dono != modulo and dono not in camadas["modulos"][modulo]:
            return f"{modulo} não pode incluir {dono} (camadas.toml)"
        return None
    if "/" not in alvo and "." not in alvo:
        return None
    donos = [m for prefixo, m in camadas["bibliotecas"].items() if alvo.startswith(prefixo)]
    if not donos:
        return f"<{alvo}> não está em [bibliotecas] de camadas.toml"
    if not any(modulo in m for m in donos):
        return f"{modulo} não pode incluir <{alvo}> (camadas.toml)"
    return None


def confere_includes(raiz, camadas):
    for path in arquivos(raiz, "src"):
        partes = path.relative_to(raiz).parts
        rel, modulo = "/".join(partes), partes[1]
        if len(partes) < 3 or modulo not in camadas["modulos"]:
            yield f"{rel}: fora de um módulo de camadas.toml"
            continue
        conteudo = texto(path)
        for m in INCLUDE.finditer(conteudo):
            if erro := erro_include(modulo, m[1], m[2], camadas):
                yield f"{rel}:{conteudo.count(chr(10), 0, m.start(2)) + 1}: {erro}"


def confere_cmake(raiz, modulos):
    path = raiz / "src/CMakeLists.txt"
    declarados = {}
    if path.exists():
        conteudo = re.sub(r"#.*", "", texto(path))
        for nome, corpo in MODULO.findall(conteudo):
            deps = re.search(r"DEPENDE((?:\s+[a-z_]+)+)", corpo)
            declarados[nome] = set(deps[1].split()) if deps else set()
        if "target_link_libraries" in conteudo:
            yield "src/CMakeLists.txt: ligue módulos com adam_modulo(... DEPENDE ...), não com target_link_libraries"
    for nome, deps in declarados.items():
        if nome not in modulos:
            yield f"src/CMakeLists.txt: {nome} não está em camadas.toml"
        elif sobra := deps - set(modulos[nome]):
            yield f"src/CMakeLists.txt: {nome} não pode depender de {', '.join(sorted(sobra))} (camadas.toml)"
    for pasta in sorted(p for p in (raiz / "src").glob("*") if p.is_dir()):
        if pasta.name not in declarados:
            yield f"src/{pasta.name}: sem adam_modulo em src/CMakeLists.txt"


def confere_texto(raiz, camadas):
    limite = camadas["limites"]["linhas_por_arquivo"]
    excecoes = camadas.get("excecoes", {})
    for nome, decisao in excecoes.items():
        if not (raiz / decisao).is_file() or not decisao.startswith("docs/decisoes/"):
            yield f"camadas.toml: a exceção de {nome} precisa de um arquivo em docs/decisoes/"
    for path in arquivos(raiz, "src", "tests"):
        rel = path.relative_to(raiz).as_posix()
        linhas = texto(path).splitlines()
        if len(linhas) > limite and rel not in excecoes:
            yield f"{rel}: {len(linhas)} linhas; o limite é {limite}. Divida por assunto"
        if m := RESTOS.search(rel.replace(".", " ")):
            yield f"{rel}: nome de código antigo ({m[0]})"
        for n, linha in enumerate(linhas, 1):
            if m := RESTOS.search(linha):
                yield f"{rel}:{n}: nome de código antigo ({m[0]}). Troque o código, não o guarde ao lado"
            if TODO.search(linha):
                yield f"{rel}:{n}: TODO sem dono. Escreva TODO(nome): o que falta"


def confere_dependencias(raiz):
    path = raiz / "cmake/dependencias.cmake"
    if not path.exists():
        return
    for nome, corpo in DEPENDENCIA.findall(texto(path)):
        if not re.search(r"URL_HASH\s+SHA256=[0-9a-f]{64}\b", corpo):
            yield f"cmake/dependencias.cmake: {nome} sem URL_HASH SHA256"
        ficha = raiz / f"docs/decisoes/dep-{nome}.md"
        if not ficha.exists():
            yield f"cmake/dependencias.cmake: {nome} sem docs/decisoes/dep-{nome}.md"
            continue
        campos = dict(re.findall(r"^- (Versão|Licença|Motivo): *(\S.*)$", texto(ficha), re.M))
        for campo in ("Versão", "Licença", "Motivo"):
            if campo not in campos:
                yield f"docs/decisoes/dep-{nome}.md: falta a linha “- {campo}: ...”"
        if "Versão" in campos and campos["Versão"] not in corpo:
            yield f"docs/decisoes/dep-{nome}.md: a versão não é a de cmake/dependencias.cmake"


def confere_pares(raiz):
    """Todo leitor de arquivo tem fuzzing; toda passada de imagem tem referência."""
    for path in sorted((raiz / "src").rglob("*_reader.cpp")):
        if not (raiz / "tests/fuzz" / path.name).exists():
            yield f"{path.relative_to(raiz).as_posix()}: leitor sem tests/fuzz/{path.name}"
    for path in sorted((raiz / "src/render/passes").glob("*.cpp")):
        if not (raiz / f"tests/imagens/{path.stem}.png").exists():
            yield f"{path.relative_to(raiz).as_posix()}: passada sem tests/imagens/{path.stem}.png"


def confere_commits(raiz, desde):
    def git(*args):
        return subprocess.run(["git", "-C", raiz, "-c", "core.quotePath=false", *args],
                              capture_output=True, text=True, encoding="utf8", check=True).stdout

    for commit in git("rev-list", "--no-merges", f"{desde}..HEAD").split():
        nomes = git("show", "--format=", "--name-only", commit).splitlines()
        protegidos = [n for n in nomes if n.startswith(PROTEGIDOS)]
        if protegidos and any(n.startswith("src/") for n in nomes):
            yield f"commit {commit[:8]}: muda {protegidos[0]} junto com src/. Separe em dois commits"


def confere(raiz, desde=None):
    camadas = tomllib.loads(texto(raiz / "camadas.toml"))
    erros = [*confere_camadas(camadas["modulos"]), *confere_includes(raiz, camadas),
             *confere_cmake(raiz, camadas["modulos"]), *confere_texto(raiz, camadas),
             *confere_dependencias(raiz), *confere_pares(raiz)]
    if desde:
        erros += confere_commits(raiz, desde)
    return erros


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    parser.add_argument("raiz", nargs="?", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--desde", metavar="REF")
    args = parser.parse_args()
    erros = confere(args.raiz, args.desde)
    print("\n".join(erros) or "Regras de organização: tudo certo")
    return bool(erros)


if __name__ == "__main__":
    sys.exit(main())
