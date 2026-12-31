#!/usr/bin/env python3
"""Confere a Adam: formata, compila, testa e analisa. Mostra só o que falhou e como consertar.

    python3 scripts/check.py                o de todo dia: tudo no modo dev, e o clang-tidy no que mudou
    python3 scripts/check.py luz '^agua$'   só regras, compilação e os testes com esses nomes
    python3 scripts/check.py --atualiza     regrava os resumos e as imagens de referência que mudaram
    python3 scripts/check.py --tudo         o modo memoria, o clang-tidy em tudo e uma foto de cada quadro

A CI roda uma parte por máquina: --parte codigo, dev ou memoria, com --fatia 1/3 para um terço dos testes.
"""
import argparse
import os
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from regras import confere

RAIZ = Path(__file__).resolve().parents[1]
LOGS = RAIZ / "build/check"
NUCLEOS = os.cpu_count() or 1
VIGIAS = max(1, NUCLEOS - 2)  # deixa a máquina utilizável
GUARDADOS = "^(estado|fisica|onda|atores|imagem)"  # os testes que têm valores em tests/esperado e tests/imagens
ERRO = re.compile(r"error:|erro:|Error\b|^FAIL|undefined reference|\.py\", line", re.I)


class Falha(Exception):
    pass


def roda(nome, *comando, **ambiente):
    """Roda com a saída em build/check/<nome>.log. Se falhar, mostra só as linhas do erro."""
    log = LOGS / f"{nome}.log"
    with log.open("w", encoding="utf8") as arquivo:
        r = subprocess.run([str(c) for c in comando], cwd=RAIZ, stdout=arquivo, stderr=subprocess.STDOUT,
                           env={**os.environ, **ambiente})
    if r.returncode:
        linhas = log.read_text(encoding="utf8", errors="replace").splitlines()
        erros = [i for i, linha in enumerate(linhas) if ERRO.search(linha)][:8]
        perto = sorted({j for i in erros for j in range(i, min(i + 4, len(linhas)))}) or range(max(0, len(linhas) - 25), len(linhas))
        raise Falha(f"{nome} (inteiro em {log.relative_to(RAIZ)})\n" + "\n".join(linhas[j][:300] for j in perto))


def git(*args):
    r = subprocess.run(["git", "-c", "core.quotePath=false", *args], cwd=RAIZ, capture_output=True, text=True, encoding="utf8")
    return r.stdout.split("\n") if r.returncode == 0 else []


def codigo(so_o_que_mudou):
    """Os .cpp e .hpp do repositório, ou só os que diferem do que já está em origin/main."""
    todos = {n for n in git("ls-files", "-co", "--exclude-standard", "src/*.[ch]pp", "tests/*.[ch]pp")
             if n and not n.startswith("tests/plantado/") and (RAIZ / n).exists()}
    base = git("merge-base", "HEAD", "origin/main")
    if not so_o_que_mudou or not base:
        return sorted(todos)
    mudou = {*git("diff", "--name-only", base[0]), *git("ls-files", "-o", "--exclude-standard")}
    return sorted(todos & mudou)


def confere_regras():
    if erros := confere(RAIZ):
        raise Falha("regras\n" + "\n".join(erros))


def formata(arquivos, so_confere):
    if arquivos:
        roda("formato", "clang-format", *(["--dry-run", "--Werror"] if so_confere else ["-i"]), *arquivos)


def compila(modo):
    if not (RAIZ / f"build/{modo}/build.ninja").exists():
        roda(f"prepara_{modo}", "cmake", "--preset", modo)
    roda(f"compila_{modo}", "cmake", "--build", f"build/{modo}", "--parallel", VIGIAS)


def testa(modo, *filtro, **ambiente):
    lista = LOGS / f"testes_{modo}.xml"
    lista.unlink(missing_ok=True)
    try:
        roda(f"testes_{modo}", "ctest", "--test-dir", f"build/{modo}", "--no-tests=error", "--output-on-failure",
             "--output-junit", lista, "-j", VIGIAS, *filtro, **ambiente)
    except Falha:
        if not lista.exists():
            raise
        ruins = [t for t in ET.parse(lista).getroot().iter("testcase") if t.get("status") == "fail"]
        if not ruins:
            raise
        partes = []
        for t in ruins:
            linhas = (t.findtext("system-out") or "").strip().splitlines()
            inicio = next((i for i, linha in enumerate(linhas) if linha.startswith(("FAIL:", "ERROR:"))), max(0, len(linhas) - 20))
            partes.append(f"-- {t.get('name')}\n" + "\n".join(linha[:300] for linha in linhas[inicio:inicio + 20]))
        raise Falha(f"{len(ruins)} teste(s) no modo {modo} (inteiro em build/check/testes_{modo}.log)\n" + "\n".join(partes) +
                    f"\nDe novo, só eles: python3 scripts/check.py {' '.join('^' + t.get('name') + '$' for t in ruins)}") from None


def analisa(arquivos, modo="dev"):
    """clang-tidy. Um cabeçalho é visto pelo .cpp de mesmo nome. Só o modo memoria compila os de tests/fuzz."""
    fontes = sorted({n for a in arquivos if (RAIZ / (n := re.sub(r"\.hpp$", ".cpp", a))).exists()
                     and n.startswith("tests/fuzz/") == (modo == "memoria")})
    if not fontes:
        return

    def um(fonte):
        r = subprocess.run(["clang-tidy", "--quiet", "-p", f"build/{modo}", fonte], cwd=RAIZ, capture_output=True, text=True)
        return r.stdout.strip() if r.returncode else ""
    with ThreadPoolExecutor(VIGIAS) as grupo:
        ruins = [saida for saida in grupo.map(um, fontes) if saida]
    if ruins:
        raise Falha("clang-tidy\n" + "\n".join(linha for saida in ruins for linha in saida.splitlines() if "error:" in linha))


def passos(args):
    """O que rodar, em ordem. Para no primeiro que falhar: o resto depende dele."""
    fatia = []
    if args.fatia:
        qual, quantas = args.fatia.split("/")
        fatia = ["-I", f"{qual},,{quantas}"]
    if args.parte == "codigo":
        return [("regras", confere_regras), ("formato", lambda: formata(codigo(False), True)),
                ("compila", lambda: compila("dev")), ("clang-tidy", lambda: analisa(codigo(False)))]
    if args.parte:
        fuzz = [("clang-tidy", lambda: analisa(codigo(False), "memoria"))] if args.parte == "memoria" else []
        return [("compila", lambda: compila(args.parte)), ("testes", lambda: testa(args.parte, *fatia)), *fuzz]
    mudou = codigo(True)
    comeco = [("formato", lambda: formata(mudou, False)), ("regras", confere_regras), ("compila", lambda: compila("dev"))]
    if args.atualiza:
        return [*comeco, ("regrava", lambda: testa("dev", "-R", GUARDADOS, ADAM_ATUALIZA="1"))]
    if args.testes:
        return [*comeco, ("testes", lambda: testa("dev", "-R", "|".join(args.testes)))]
    if args.tudo:
        return [*comeco, ("testes", lambda: testa("dev", ADAM_TODO_QUADRO="1")), ("clang-tidy", lambda: analisa(codigo(False))),
                ("compila memoria", lambda: compila("memoria")), ("testes memoria", lambda: testa("memoria")),
                ("clang-tidy memoria", lambda: analisa(codigo(False), "memoria"))]
    return [*comeco, ("testes", lambda: testa("dev")), ("clang-tidy", lambda: analisa(mudou))]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    parser.add_argument("testes", nargs="*", help="nomes de testes, ou parte deles")
    parser.add_argument("--atualiza", action="store_true")
    parser.add_argument("--tudo", action="store_true")
    parser.add_argument("--parte", choices=("codigo", "dev", "memoria"))
    parser.add_argument("--fatia", metavar="N/M")
    args = parser.parse_args()
    LOGS.mkdir(parents=True, exist_ok=True)
    tempos = []
    for nome, passo in passos(args):
        inicio = time.monotonic()
        try:
            passo()
        except Falha as falha:
            print(f"FALHOU: {falha}")
            return 1
        tempos.append(f"{nome} {time.monotonic() - inicio:.0f} s")
    print("Passou:", ", ".join(tempos))
    if args.atualiza:
        print("Confira o que mudou e abra as imagens antes do commit:", *git("status", "--short", "tests/esperado", "tests/imagens"), sep="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
