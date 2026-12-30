"""Escreve docs/campos.md a partir dos componentes da engine e dos comentários deles.

Com --conferir, só diz se a página está em dia.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PAGINA = ROOT / "docs/campos.md"
GRUPOS = [("Lugar, cenas e pais", "src/estado/visual.cpp", {"place"}), ("", "src/estado/family.cpp", None),
          ("Corpos e movimento", "src/fisica/components.cpp", None),
          ("Aparência, água, câmera e luz", "src/estado/visual.cpp", None),
          ("Som, telas, tempo e opções", "src/estado/services.cpp", None)]
PARTES = re.compile(r'(?P<nota>//[^\n]*)|(?P<texto>"(?:[^"\\]|\\.)*")|(?P<sinal>[{},])|(?P<resto>[^\s{},"/]+|/)')
ENGINE = "Daqui para baixo, quem escreve é a engine."


def valor(cru):
    """O valor inicial como se escreve em Luau."""
    cru = re.sub(r"(?<=\d)F\b", "", "".join(cru))
    if cru.startswith("Vec3"):
        medidas = cru[5:-1].split(",") if cru != "Vec3{}" else ["0", "0", "0"]
        return "vetor " + ", ".join(medidas)
    if cru.startswith("EntityId"):
        return "nenhum objeto"
    if "string" in cru or cru.startswith("Text"):
        return re.search(r'"(.*)"', cru).group(0) if '"' in cru else '""'
    return cru.removesuffix(".0")


def componentes(caminho):
    fonte = (ROOT / caminho).read_text(encoding="utf8")
    partes = [(m.lastgroup, m.group(), fonte.count("\n", 0, m.start()), m.start() - fonte.rfind("\n", 0, m.start()))
              for m in PARTES.finditer(fonte)]
    achados, soltas, anterior, da_engine = [], [], None, False
    campo_em = -1  # a linha em que o último campo acaba: um comentário de outra linha não é dele
    i = 0
    while i < len(partes):
        tipo, texto, linha, coluna = partes[i]
        if tipo == "nota":
            nota = texto[2:].strip()
            no_fim = i and partes[i - 1][2] == linha and partes[i - 1][0] != "nota"
            segue = not no_fim and anterior and anterior[1:] == (linha - 1, coluna)
            if nota.startswith("namespace") or nota == "Daqui para baixo, tudo fica no objeto state.":
                pass
            elif (segue or no_fim and achados and linha == campo_em) and achados[-1]["campos"]:
                alvo = anterior[0] if segue else achados[-1]["campos"][-1]["notas"]
                alvo.append(nota)
                anterior = (alvo, linha, coluna)
            elif nota == ENGINE:
                da_engine = True
            else:
                soltas = [*soltas, nota] if soltas and soltas_ate == linha - 1 else [nota]
                soltas_ate = linha
        elif texto == "{" and i + 3 < len(partes) and partes[i + 1][0] == "texto" and partes[i + 2][1] == ",":
            nome = partes[i + 1][1][1:-1]
            dentro = next(p[1] for p in partes[i + 4:] if p[0] != "nota")
            if partes[i + 3][1] == "{" and dentro == "{":
                achados.append({"nome": nome, "notas": soltas, "campos": [], "traz": ""})
                soltas, da_engine = [], False
                i += 3
            else:
                fim, fundo, cru = i + 3, 0, []
                while fundo or partes[fim][1] != "}":
                    fundo += {"{": 1, "}": -1}.get(partes[fim][1], 0)
                    if partes[fim][0] != "nota":
                        cru.append(partes[fim][1])
                    fim += 1
                achados[-1]["campos"].append({"nome": nome, "valor": valor(cru), "notas": soltas, "engine": da_engine})
                soltas, campo_em = [], partes[fim][2]
                i = fim
        elif tipo == "texto" and achados and partes[i + 1][1] == "}":
            achados[-1]["traz"] = texto[1:-1]
        i += 1
    return achados


def ancora(nome, do_state):
    return nome.lower() + ("-state" if nome in do_state else "")


def pagina():
    jogo = (ROOT / "src/jogo/game.cpp").read_text(encoding="utf8")
    do_state = set(re.findall(r'"(\w+)"', re.search(r"const name : \{(.*?)\}\)", jogo, re.S).group(1)))
    linhas = ["# Todos os campos", "",
              "Gerado por `python3 scripts/campos.py` dos comentários do código; não edite aqui.", "",
              "`spawn(\"look\", \"body\", { image = \"a.png\" })` cria um objeto com esses componentes, e cada campo se lê "
              "direto nele: `objeto.image`. Ângulos em radianos, distâncias em metros e tempos em segundos, salvo onde diz "
              "outra coisa. Os componentes marcados com **state** já existem em `state`: escreva `state.eye`."]
    indice = len(linhas)
    nomes = []
    for titulo, caminho, so in GRUPOS:
        if titulo:
            nomes.append((titulo, []))
            linhas += ["", f"## {titulo}"]
        for c in componentes(caminho):
            if (so is not None and c["nome"] not in so) or (so is None and c["nome"] == "place"):
                continue
            linhas += ["", f"### `{c['nome']}`" + (" (state)" if c["nome"] in do_state else ""), ""]
            nomes[-1][1].append(c["nome"])
            texto = " ".join(c["notas"])
            if c["traz"]:
                texto = f"{texto} Traz junto `{c['traz']}`.".strip()
            linhas += [texto, ""] if texto else []
            linhas += ["| Campo | Começa em | O que é |", "|---|---|---|"]
            for f in c["campos"]:
                nota = " ".join(f["notas"]).replace("|", "\\|")
                nota = (nota + " *(a engine escreve)*").strip() if f["engine"] else nota
                linhas.append(f"| `{f['nome']}` | `{f['valor']}` | {nota} |")
    linhas[indice:indice] = ["", *(f"- **{titulo}:** " + ", ".join(f"[{n}](#{ancora(n, do_state)})" for n in lista)
                                   for titulo, lista in nomes)]
    return "\n".join(linhas) + "\n"


def main():
    if "--conferir" not in sys.argv:
        PAGINA.write_text(pagina(), encoding="utf8")
        return 0
    if PAGINA.read_text(encoding="utf8") == pagina():
        return 0
    print("docs/campos.md está atrasada: rode python3 scripts/campos.py")
    return 1


if __name__ == "__main__":
    sys.exit(main())
