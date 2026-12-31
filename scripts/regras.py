"""O que nem o compilador nem os testes veem: quem inclui quem, dependência sem trava, leitor sem fuzzing.

Só entra aqui o que já escondeu ou esconderia um defeito, e toda mensagem diz como consertar. scripts/check.py chama.
"""
import re
import tomllib
from pathlib import Path

CODIGO = {".cpp", ".hpp", ".c", ".h", ".slang", ".luau"}
INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.M)
MODULO = re.compile(r"adam_modulo\(\s*(\w+)([^)]*)\)", re.S)
DEPENDENCIA = re.compile(r"FetchContent_Declare\(\s*(\w+)(.*?)\)", re.S)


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
                yield f"camadas.toml: {nome} depende de {dep}, que não existe. Declare-o em [modulos] ou tire-o da lista"
    if achado := ciclo(modulos):
        yield f"camadas.toml: ciclo entre módulos: {' → '.join(achado)}. Passe o que os dois usam para o módulo de baixo"


def erro_include(modulo, tipo, alvo, camadas):
    if tipo == '"':
        dono = alvo.split("/")[0]
        if "/" not in alvo or dono not in camadas["modulos"]:
            return f'escreva "módulo/arquivo.hpp", com um módulo de camadas.toml, e não "{alvo}"'
        if dono != modulo and dono not in camadas["modulos"][modulo]:
            return (f"{modulo} não pode incluir {dono}. Receba o dado por parâmetro, mova o código, "
                    f"ou acrescente {dono} a {modulo} em camadas.toml se a dependência for mesmo desejada")
        return None
    if "/" not in alvo and "." not in alvo:
        return None
    donos = [m for prefixo, m in camadas["bibliotecas"].items() if alvo.startswith(prefixo)]
    if not donos:
        return f"<{alvo}> não está em [bibliotecas] de camadas.toml. Acrescente a linha com o módulo que a usa"
    if not any(modulo in m for m in donos):
        return f"{modulo} não pode incluir <{alvo}>. Só pode: {', '.join(donos[0])}. Esconda-a atrás de uma função de lá"
    return None


def confere_includes(raiz, camadas):
    for path in arquivos(raiz, "src"):
        partes = path.relative_to(raiz).parts
        rel, modulo = "/".join(partes), partes[1]
        if len(partes) < 3 or modulo not in camadas["modulos"]:
            yield f"{rel}: fora de um módulo. Ponha o arquivo em src/<módulo>/, com o módulo em camadas.toml"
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
            yield f"src/CMakeLists.txt: {nome} não está em camadas.toml. Acrescente-o em [modulos]"
        elif sobra := deps - set(modulos[nome]):
            yield f"src/CMakeLists.txt: {nome} não pode depender de {', '.join(sorted(sobra))}. Iguale DEPENDE e camadas.toml"
    for pasta in sorted(p for p in (raiz / "src").glob("*") if p.is_dir()):
        if pasta.name not in declarados:
            yield f"src/{pasta.name}: sem adam_modulo em src/CMakeLists.txt. Declare o módulo lá"


def confere_tamanho(raiz, limite):
    for path in arquivos(raiz, "src", "tests"):
        if (linhas := len(texto(path).splitlines())) > limite:
            yield f"{path.relative_to(raiz).as_posix()}: {linhas} linhas; o limite é {limite}. Divida por assunto"


def confere_dependencias(raiz):
    path = raiz / "cmake/dependencias.cmake"
    if not path.exists():
        return
    for nome, corpo in DEPENDENCIA.findall(texto(path)):
        if not re.search(r"URL_HASH\s+SHA256=[0-9a-f]{64}\b", corpo):
            yield f"cmake/dependencias.cmake: {nome} sem URL_HASH SHA256. Baixe o arquivo e escreva o sha256sum dele"
        ficha = raiz / f"docs/decisoes/dep-{nome}.md"
        if not ficha.exists():
            yield f"cmake/dependencias.cmake: {nome} sem docs/decisoes/dep-{nome}.md. Crie-a com as linhas “- Licença:” e “- Motivo:”"
            continue
        campos = dict(re.findall(r"^- (Licença|Motivo): *(\S.*)$", texto(ficha), re.M))
        for campo in ("Licença", "Motivo"):
            if campo not in campos:
                yield f"docs/decisoes/dep-{nome}.md: falta a linha “- {campo}: ...”"


def confere_pares(raiz):
    """Todo leitor de arquivo tem fuzzing; toda passada de imagem tem referência."""
    for path in sorted((raiz / "src").rglob("*_reader.cpp")):
        if not (raiz / "tests/fuzz" / path.name).exists():
            yield f"{path.relative_to(raiz).as_posix()}: leitor sem tests/fuzz/{path.name}. Copie um vizinho e liste-o em tests/CMakeLists.txt"
    for path in sorted((raiz / "src/render/passes").glob("*.cpp")):
        if not (raiz / f"tests/imagens/{path.stem}.png").exists():
            yield (f"{path.relative_to(raiz).as_posix()}: passada sem tests/imagens/{path.stem}.png. Ponha a cena em casos, "
                   "em tests/imagem.py, e rode scripts/check.py --atualiza")


def confere(raiz):
    camadas = tomllib.loads(texto(raiz / "camadas.toml"))
    return [*confere_camadas(camadas["modulos"]), *confere_includes(raiz, camadas), *confere_cmake(raiz, camadas["modulos"]),
            *confere_tamanho(raiz, camadas["limites"]["linhas_por_arquivo"]), *confere_dependencias(raiz), *confere_pares(raiz)]
