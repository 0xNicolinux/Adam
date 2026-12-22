"""Briefing obrigatório de um jogo novo: estilo, escopo e direção antes do código.

    python3 tools/brief.py perguntas [briefing.json]   # o que ainda falta perguntar
    python3 tools/brief.py modelo briefing.json        # cria o esqueleto vazio
    python3 tools/brief.py conferir briefing.json      # valida antes de criar

Cada resposta tem uma origem: "usuario" (está no pedido ou foi respondida) ou
"delegado" (o usuário disse para o agente decidir; exige a fala e a justificativa).
Não existe origem "o agente presumiu": o que falta se pergunta.
"""

import argparse
import json
import sys
from pathlib import Path

VERSION = 1

# As opções abrem o leque; a ordem não indica preferência. Adapte ao jogo pedido.
QUESTIONS = {
    "estilo": (
        "Que estilo visual?",
        ("vetorial chapado | traço à mão (tinta, lápis, aquarela) | recorte/colagem/papel | "
         "HQ/cel shading | 3D low-poly | 3D com texturas mais realistas | pixel art | "
         "abstrato/tipográfico | outro | você decide"),
    ),
    "direcao_de_arte": (
        "Qual o tema, o clima e as cores? (onde e quando se passa, o que deve transmitir)",
        ("claro e alegre | sóbrio e minimalista | aconchegante | sombrio e tenso | "
         "lugar ou época específicos (quais?) | cores ou marca que já existem | você decide"),
    ),
    "inspiracoes": (
        "Que jogos, filmes, artistas ou imagens servem de referência? O que aproveitar de cada um?",
        "cite de 1 a 3 (nomes, links ou imagens) | nenhuma em especial | você decide",
    ),
    "escopo": (
        "Qual o tamanho desta entrega?",
        ("teste de uma mecânica | uma fase completa com menu, vitória e derrota | "
         "jogo pequeno com várias fases ou modos | outro (prazo?) | você decide"),
    ),
    "plataforma_controles": (
        "Onde vai rodar e com que controles?",
        "Linux | Windows | os dois; teclado | teclado e mouse | controle | você decide",
    ),
    "assets": (
        "O que você já tem? (arte, modelos, sons, música, logo)",
        ("tenho arquivos (onde estão?) | não tenho, providencie CC0 ou gere | "
         "quero fornecer depois (o quê?) | você decide"),
    ),
}
ORIGINS = ("usuario", "delegado")
BLANK = {"", "?", "...", "-", "todo", "tbd", "a definir", "você decide", "voce decide"}


def filled(value):
    return isinstance(value, str) and value.strip().rstrip(".!").lower() not in BLANK


def problems(brief):
    """Devolve {campo: problema}; vazio quando o briefing pode ser usado."""
    if not isinstance(brief, dict):
        return {"arquivo": "o briefing precisa ser um objeto JSON"}
    found = {}
    if brief.get("versao") != VERSION:
        found["versao"] = f"use {VERSION}"
    if not filled(brief.get("pedido")):
        found["pedido"] = "copie o pedido original do usuário"
    answers = brief.get("respostas")
    if not isinstance(answers, dict):
        answers = {}
    for key in QUESTIONS:
        item = answers.get(key)
        if not isinstance(item, dict):
            found[key] = "sem resposta"
        elif item.get("origem") not in ORIGINS:
            found[key] = 'origem deve ser "usuario" ou "delegado"'
        elif not filled(item.get("resposta")):
            found[key] = "resposta vazia"
        elif item["origem"] == "delegado" and not (
            filled(item.get("justificativa"))
            and isinstance(item.get("fala"), str)
            and item["fala"].strip()
        ):
            found[key] = (
                "delegado exige fala (palavras do usuário) e justificativa da escolha"
            )
    return found


def skeleton():
    empty = {"origem": "", "resposta": ""}
    return {
        "versao": VERSION,
        "pedido": "",
        "respostas": {key: dict(empty) for key in QUESTIONS},
    }


def questions(keys):
    lines = []
    for n, key in enumerate((k for k in QUESTIONS if k in keys), 1):
        ask, options = QUESTIONS[key]
        lines.append(f"{n}. [{key}] {ask}\n   {options}")
    return "\n".join(lines)


def read(path):
    return json.loads(Path(path).read_text(encoding="utf8"))


def load(path):
    """Lê e valida; ValueError traz o que falta e as perguntas correspondentes."""
    brief = read(path)
    found = problems(brief)
    if found:
        text = "\n".join(f"- {key}: {why}" for key, why in found.items())
        ask = questions(found)
        raise ValueError(
            f"briefing incompleto em {path}:\n{text}"
            + (f"\n\nPergunte ao usuário:\n{ask}" if ask else "")
        )
    return brief


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("cmd", choices=["perguntas", "modelo", "conferir"])
    parser.add_argument("arquivo", type=Path, nargs="?")
    args = parser.parse_args()
    try:
        if args.cmd == "perguntas":
            missing = problems(read(args.arquivo)) if args.arquivo else QUESTIONS
            print(questions(missing) or "Nada a perguntar: o briefing está completo.")
        elif not args.arquivo:
            parser.error("informe o arquivo")
        elif args.cmd == "modelo":
            args.arquivo.parent.mkdir(parents=True, exist_ok=True)
            with args.arquivo.open("x", encoding="utf8") as stream:
                json.dump(skeleton(), stream, indent=2, ensure_ascii=False)
                stream.write("\n")
        else:
            load(args.arquivo)
            print("briefing completo")
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
