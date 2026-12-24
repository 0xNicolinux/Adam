"""Cria, confere e investiga jogos da Adam.

    python3 tools/adam.py new ../adam-jogos/nome --template platformer --brief build/briefing.json
    python3 tools/adam.py check ../adam-jogos/nome --shot
    python3 tools/adam.py check ../adam-jogos/* --jobs 4
    python3 tools/adam.py changes build/review-x/trace.jsonl entities.hero.x
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from itertools import zip_longest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import brief

ROOT = Path(__file__).resolve().parents[1]
TEMPLATES = ROOT / "templates"
LIMIT = 100_000  # passos por fita
CORES = os.cpu_count() or 2
MISSING = object()


def executable(given=None):
    """O executável informado, ou o que estiver em build/."""
    if given:
        return Path(given).resolve()
    name = "adam.exe" if os.name == "nt" else "adam"
    for folder in ("build", "build/Release"):
        if (ROOT / folder / name).is_file():
            return ROOT / folder / name
    raise ValueError("compile antes: cmake -S . -B build && cmake --build build --parallel")


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n", encoding="utf8")


def read_json(path):
    try:
        return json.loads(path.read_text(encoding="utf8"))
    except FileNotFoundError:
        raise ValueError(f"arquivo ausente: {path}") from None
    except json.JSONDecodeError as error:
        raise ValueError(f"{path}:{error.lineno}:{error.colno}: JSON inválido: {error.msg}") from None


def read_tape(path):
    """As entradas de uma fita, uma por quadro."""
    if not path.is_file():
        raise ValueError(f"arquivo ausente: {path}")
    frames = []
    for number, line in enumerate(path.read_text(encoding="utf8").splitlines(), 1):
        if not line.strip():
            continue
        try:
            row = json.loads(line)
        except json.JSONDecodeError as error:
            raise ValueError(f"{path}:{number}: JSON inválido: {error.msg}") from None
        steps = row.get("steps") if isinstance(row, dict) else None
        if type(steps) is not int or not 0 <= steps <= LIMIT - len(frames):
            raise ValueError(f'{path}:{number}: esperado {{"steps":N,"input":{{...}}}}, até {LIMIT} passos')
        frames += [row.get("input", {})] * steps
    if not frames:
        raise ValueError(f"fita vazia: {path}")
    return frames


def write_tape(path, frames):
    path.write_text("".join(json.dumps({"steps": 1, "input": i}) + "\n" for i in frames), encoding="utf8")


def lookup(state, path):
    """Campo por caminho; em listas vale o id ou a posição, começando em 1."""
    for key in path.split("."):
        if isinstance(state, dict):
            state = state.get(key, MISSING)
        elif isinstance(state, list):
            named = [e for e in state if isinstance(e, dict) and e.get("id") == key]
            if named:
                state = named[0]
            elif key.isdecimal() and 1 <= int(key) <= len(state):
                state = state[int(key) - 1]
            else:
                return MISSING
        else:
            return MISSING
    return state


def matches(actual, wanted):
    if isinstance(wanted, dict) and wanted and set(wanted) <= {"min", "max"}:
        return (type(actual) in (int, float)
                and wanted.get("min", actual) <= actual <= wanted.get("max", actual))
    return actual == wanted and isinstance(actual, bool) == isinstance(wanted, bool)


def create(args):
    target = args.folder.resolve()
    if target.is_relative_to(ROOT) and not target.is_relative_to(ROOT / "build"):
        raise ValueError("jogos ficam fora do repositório da engine; use, por exemplo, "
                         f"{ROOT.parent / 'adam-jogos' / target.name}")
    # A trava do briefing vem antes de qualquer escrita em disco.
    if args.brief:
        answers = brief.load(args.brief)
    elif args.sem_briefing:
        answers = {"versao": brief.VERSION, "sem_briefing": True}
    else:
        raise ValueError(
            "jogo novo exige briefing. Pergunte ao usuário o que ele ainda não disse, grave as "
            "respostas e passe --brief ARQUIVO.\n\n" + brief.questions(brief.QUESTIONS)
            + "\n\nEsqueleto: python3 tools/brief.py modelo build/briefing.json"
            + "\nFluxo: .agents/skills/adam-briefing/SKILL.md")
    if args.folder.exists():
        raise ValueError(f"já existe: {args.folder}")
    shutil.copytree(TEMPLATES / args.template, args.folder)
    (args.folder / "assets").mkdir(exist_ok=True)
    write_json(args.folder / "brief.json", answers)
    if args.template == "basico":
        scene = read_json(args.folder / "scene.json")
        write_json(args.folder / "scene.json", {**scene, "title": args.folder.name})
    print(f'python3 tools/adam.py check "{args.folder}"')


def briefing_status(folder):
    path = folder / "brief.json"
    if not path.exists():
        return "ausente"
    try:
        data = brief.read(path)
    except (OSError, ValueError):
        return "incompleto"
    if isinstance(data, dict) and data.get("sem_briefing"):
        return "teste"
    return "incompleto" if brief.problems(data) else "ok"


def play(exe, folder, *options):
    """Roda uma partida sem janela e devolve o estado final; a falha traz o erro com arquivo e linha."""
    limit = 60
    if "--replay" in options:  # fita longa ganha mais tempo: ao menos 500 passos por segundo
        with open(options[options.index("--replay") + 1], encoding="utf8") as tape:
            limit = max(limit, sum(json.loads(line).get("steps", 1) for line in tape if line.strip()) // 500)
    try:
        done = subprocess.run([str(exe), str(folder), "--headless", *map(str, options)],
                              capture_output=True, encoding="utf8", errors="replace", timeout=limit)
    except subprocess.TimeoutExpired:
        raise ValueError(f"a partida não terminou em {limit} s: passo ou desenho pesado demais") from None
    if done.returncode:
        raise ValueError(done.stderr.strip()[-1500:] or f"o executável saiu com {done.returncode}")
    return json.loads(done.stdout)


def digests(*paths):
    """As linhas de resumo, uma por quadro, sem interpretar."""
    for path in paths:
        with path.open(encoding="utf8") as stream:
            yield from stream


def review(folder, tape, exe, out, shot):
    """Joga a fita inteira e, ao mesmo tempo, em duas metades ligadas por um save. Devolve o estado final."""
    frames = read_tape(tape)
    start = read_json(folder / "scene.json").get("frame", 0)
    middle = len(frames) // 2
    whole, half, rest = (out / f"{name}.digest" for name in ("inteira", "metade", "resto"))
    saved, tail = out / "meio.json", out / "resto.jsonl"
    write_tape(tail, frames[middle:])

    def split():
        # A partida para no meio e continua em outro processo, a partir do save. Se der
        # diferente, o jogo guarda algo fora de s ou depende de algo que não se repete.
        play(exe, folder, "--replay", tape, "--frames", start + middle, "--digest", half, "--save", saved)
        play(exe, folder, "--load", saved, "--replay", tail, "--digest", rest,
             *(["--shot", out / "review.png"] if shot else []))

    with ThreadPoolExecutor(1) as pool:
        second = pool.submit(split)
        state = play(exe, folder, "--replay", tape, "--trace", out / "trace.jsonl", "--digest", whole)
        second.result()
    for number, (a, b) in enumerate(zip_longest(digests(whole), digests(half, rest), fillvalue="{}")):
        if a != b:
            a, b = json.loads(a), json.loads(b)
            keys = [k for k in {**a, **b} if a.get(k) != b.get(k)]
            why = ("depois de carregar o save: game.lua guarda algo em variável local ou global em vez de s?"
                   if number >= middle else "entre duas partidas iguais")
            raise ValueError(f"o replay divergiu no quadro {start + number + 1} em {', '.join(keys)}, {why}")
    for path in (whole, half, rest):
        path.unlink()
    return state, len(frames)


def first_frame(folder, exe, out):
    """A janela desenha a cena antes do primeiro passo, quando o jogo ainda não preparou o estado."""
    start = read_json(folder / "scene.json").get("frame", 0)
    try:
        play(exe, folder, "--frames", start, "--shot", out / "primeiro.png")
    except ValueError as error:
        if "precisa de uma placa de vídeo com Vulkan" in str(error):
            return "sem placa com Vulkan"
        raise ValueError(f"ao abrir, o desenho antes do primeiro passo falhou: {error}") from None
    return "ok"


def tapes(folder):
    """As fitas do jogo e o que cada uma espera: smoke.jsonl e as de fitas/."""
    return [(folder / "smoke.jsonl", folder / "expected.json"),
            *((tape, tape.with_suffix(".json")) for tape in sorted((folder / "fitas").glob("*.jsonl")))]


def verify(folder, tape, wanted_path, exe, out, shot):
    report = {"ready": False, "human_review": "pending", "game": folder.name, "tape": tape.stem,
              "output": str(out), "briefing": briefing_status(folder)}
    try:
        if tape.name == "smoke.jsonl":
            report["first_frame"] = first_frame(folder, exe, out)
        state, report["frames"] = review(folder, tape, exe, out, shot)
        write_json(out / "state.json", state)
        expected = read_json(wanted_path)
        if not isinstance(expected, dict) or not expected:
            raise ValueError(f"{wanted_path.name} precisa ter ao menos uma condição")
        for path, wanted in expected.items():
            actual = lookup(state, path)
            if actual is MISSING:
                raise ValueError(f"{path}: esperado {wanted!r}, mas o estado final não tem esse campo")
            if not matches(actual, wanted):
                raise ValueError(f"{path}: esperado {wanted!r}, veio {actual!r}")
        report["ready"] = True
    except (OSError, ValueError, TypeError) as error:
        report["error"] = str(error)
    write_json(out / "report.json", report)
    return report


def check(args):
    exe = executable(args.exe)
    if args.out:
        root = args.out.resolve()
        root.mkdir(parents=True)
    else:
        (ROOT / "build").mkdir(exist_ok=True)
        root = Path(tempfile.mkdtemp(prefix="review-", dir=ROOT / "build"))
    todo = [(folder.resolve(), *pair) for folder in args.folders for pair in tapes(folder.resolve())]

    def run(number, folder, tape, wanted):
        out = root
        if len(todo) > 1:  # várias fitas: uma pasta para cada
            out = root / f"{number:02}-{folder.name}-{tape.stem}"
            out.mkdir()
        return verify(folder, tape, wanted, exe, out, args.shot)

    # Cada fita usa dois processos; a metade dos núcleos deixa a máquina respirando.
    ready = True
    with ThreadPoolExecutor(args.jobs) as pool:
        for report in pool.map(run, range(1, len(todo) + 1), *zip(*todo)):
            print(json.dumps(report, ensure_ascii=False), flush=True)
            ready = ready and report["ready"]
    return int(not ready)


def changes(args):
    """Os quadros em que um campo do trace mudou."""
    before = MISSING
    with args.trace.open(encoding="utf8") as stream:
        for row in map(json.loads, stream):
            value = lookup(row["state"], args.field)
            value = None if value is MISSING else value
            if value != before:
                print(json.dumps({"frame": row["state"]["frame"], "input": row["input"], args.field: value},
                                 ensure_ascii=False))
                before = value


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    new = commands.add_parser("new", help="cria um jogo a partir de um modelo")
    new.add_argument("folder", type=Path)
    new.add_argument("--template", default="basico", choices=sorted(p.name for p in TEMPLATES.iterdir()))
    gate = new.add_mutually_exclusive_group()
    gate.add_argument("--brief", type=Path, help="briefing preenchido (veja tools/brief.py)")
    gate.add_argument("--sem-briefing", action="store_true",
                      help="somente testes automatizados e CI, nunca para o jogo de um usuário")
    test = commands.add_parser("check", help="desenha a abertura, joga smoke.jsonl e fitas/*.jsonl, refaz a partir de um save e confere o fim")
    test.add_argument("folders", type=Path, nargs="+", metavar="pasta")
    test.add_argument("--jobs", type=int, choices=range(1, 65), metavar="N", default=max(1, CORES // 2),
                      help="fitas ao mesmo tempo (padrão: metade dos núcleos)")
    test.add_argument("--exe", type=Path)
    test.add_argument("--out", type=Path)
    test.add_argument("--shot", action="store_true", help="captura o fim em review.png")
    watch = commands.add_parser("changes", help="mostra quando um campo mudou num trace")
    watch.add_argument("trace", type=Path)
    watch.add_argument("field")
    args = parser.parse_args()
    try:
        return {"new": create, "check": check, "changes": changes}[args.command](args) or 0
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf8")
    sys.exit(main())
