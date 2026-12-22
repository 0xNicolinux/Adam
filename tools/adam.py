"""Create a playable project or inspect changes in a Adam trace."""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import brief
import kit

# Paleta provisória de propósito: cinzas claros e papéis de cor. O briefing decide a final.
THEME = {
    "placeholder": True,
    "colors": {
        "background": "e6e4df",
        "surface": "c9c6bf",
        "text": "2b2b2b",
        "player": "3d5a80",
        "goal": "b07d2b",
        "done": "4f7d4a",
    },
    "text": {"hint": "WASD ou setas", "done": "Objetivo alcançado", "tag": "Arte provisória"},
}


def create(folder):
    folder.mkdir(parents=True, exist_ok=False)
    (folder / "assets").mkdir()
    scene = {
        "title": folder.name,
        "theme": THEME,
        "frame": 0,
        "won": False,
        "entities": [
            {
                "id": "actor",
                "x": 460,
                "y": 250,
                "w": 40,
                "h": 40,
                "color": THEME["colors"]["player"],
                "body": {"vx": 0, "vy": 0},
            },
            {
                "id": "goal",
                "x": 538,
                "y": 258,
                "w": 24,
                "h": 24,
                "color": THEME["colors"]["goal"],
            },
        ],
    }
    write_json(folder / "scene.json", scene)
    (folder / "game.lua").write_text("""function step(s, input)
  local e=adam.find(s,"actor")
  e.body.vx=240*((input.right and 1 or 0)-(input.left and 1 or 0))
  e.body.vy=240*((input.down and 1 or 0)-(input.up and 1 or 0))
  adam.integrate(e,1/60)
  e.x=adam.clamp(e.x,0,960-e.w)
  e.y=adam.clamp(e.y,0,540-e.h)
  if adam.overlap(e,adam.find(s,"goal")) then s.won=true end
  return s
end
""")
    (folder / "draw.lua").write_text("""-- Apresentação provisória: substitua conforme brief.json.
function draw(s)
  local t = s.theme
  local function c(name) return tonumber(t.colors[name], 16) end
  box(0,0,960,540,c("background"))
  local p,g = adam.find(s,"actor"), adam.find(s,"goal")
  box(g.x,g.y,g.w,g.h,c(s.won and "done" or "goal"))
  box(p.x,p.y,p.w,p.h,c("player"))
  -- texto TTF; theme.font aceita um .ttf/.otf de assets/
  local font = t.font or "sans"
  text(24,20,s.won and t.text.done or t.text.hint,c("text"),{size=24,font=font})
  if t.placeholder then text(24,512,t.text.tag,c("text"),{size=15,font=font}) end
end
""", encoding="utf8")
    (folder / "smoke.jsonl").write_text('{"steps":10,"input":{"right":true}}\n')
    write_json(
        folder / "expected.json", {"frame": 10, "entities.actor.x": 500, "won": True}
    )


def changes(path, field):
    previous = object()
    with path.open(encoding="utf8") as stream:
        for line in stream:
            row = json.loads(line)
            try:
                value = lookup(row["state"], field)
            except (KeyError, TypeError, IndexError):
                value = None
            if value != previous:
                print(
                    json.dumps(
                        {
                            "frame": row["state"]["frame"],
                            "input": row["input"],
                            field: value,
                        }
                    )
                )
                previous = value


ROOT = Path(__file__).resolve().parents[1]


def write_json(path, value):
    path.write_text(
        json.dumps(value, indent=2, allow_nan=False, ensure_ascii=False) + "\n",
        encoding="utf8",
    )


def create3(folder):
    folder.mkdir(parents=True, exist_ok=False)
    (folder / "assets").mkdir()
    scene = {
        "title": folder.name,
        "theme": THEME,
        "dimension": 3,
        "renderer": "lua",
        "frame": 0,
        "won": False,
        "entities": [
            {"id": "actor", "position": [-2, 0.5, 0]},
            {"id": "goal", "position": [2, 0.5, 0]},
        ],
    }
    write_json(folder / "scene.json", scene)
    (folder / "game.lua").write_text("""function step(s, input)
  local p = adam.find(s, "actor").position
  local goal = adam.find(s, "goal").position
  local dx = (input.right and 1 or 0) - (input.left and 1 or 0)
  local dz = (input.down and 1 or 0) - (input.up and 1 or 0)
  adam.approach3(p, {p[1]+dx,p[2],p[3]+dz}, 4)
  p[1] = adam.clamp(p[1],-5,5)
  p[3] = adam.clamp(p[3],-3,3)
  if adam.overlap3(p,{1,1,1},goal,{1,1,1}) then s.won = true end
  return s
end
""")
    (folder / "draw.lua").write_text("""-- Apresentação provisória: substitua conforme brief.json.
function draw(s)
  local t = s.theme
  local function c(name) return tonumber(t.colors[name], 16) end
  gfx.gradient(c("background"),c("background"))
  gfx.camera(3,8,10,0,0,0,46,true)
  gfx.box(0,-0.2,0,11,0.4,7,c("surface"))
  local p,g = s.entities[1].position, s.entities[2].position
  gfx.box(g[1],0.04,g[3],1,0.08,1,c(s.won and "done" or "goal"))
  gfx.ball(p[1],p[2],p[3],0.5,0.5,0.5,c("player"))
  gfx.overlay()
  -- texto TTF; theme.font aceita um .ttf/.otf de assets/
  local font = t.font or "sans"
  gfx.text(24,20,s.won and t.text.done or t.text.hint,c("text"),{size=24,font=font})
  if t.placeholder then gfx.text(24,512,t.text.tag,c("text"),{size=15,font=font}) end
end
""", encoding="utf8")
    (folder / "smoke.jsonl").write_text('{"steps":60,"input":{"right":true}}\n')
    write_json(folder / "expected.json", {"frame": 60, "won": True})


TEMPLATES = ROOT / "templates"


def create_from(folder, name):
    spec = TEMPLATES / name / "kit.json"
    if spec.exists():
        needs = json.loads(spec.read_text(encoding="utf8"))
        kit.check(needs)  # falha antes de criar a pasta
    shutil.copytree(TEMPLATES / name, folder, ignore=shutil.ignore_patterns("kit.json"))
    (folder / "assets").mkdir(exist_ok=True)
    if spec.exists():
        kit.apply(needs, folder)
    scene = json.loads((folder / "scene.json").read_text(encoding="utf8"))
    scene["title"] = folder.name
    write_json(folder / "scene.json", scene)


def read_json(path):
    try:
        return json.loads(path.read_text(encoding="utf8"))
    except FileNotFoundError:
        raise ValueError(f"arquivo ausente: {path}") from None
    except json.JSONDecodeError as error:
        raise ValueError(
            f"{path}:{error.lineno}:{error.colno}: JSON inválido: {error.msg}"
        ) from None


def commands(folder, tape=None):
    frames = []
    path = tape or folder / "smoke.jsonl"
    if not path.is_file():
        raise ValueError(f"arquivo ausente: {path}")
    for number, line in enumerate(path.read_text().splitlines(), 1):
        if not line.strip():
            continue
        where = f"{path}:{number}"
        try:
            row = json.loads(line)
        except json.JSONDecodeError as error:
            raise ValueError(f"{where}: JSON inválido: {error.msg}") from None
        if not isinstance(row, dict) or "steps" not in row:
            raise ValueError(f'{where}: esperado {{"steps":N,"input":{{...}}}}')
        count = row["steps"]
        action = row.get("input", {})
        if (
            type(count) is not int
            or not 1 <= count <= 10000 - len(frames)
            or not isinstance(action, dict)
        ):
            raise ValueError(
                f"{where}: expected 1..10000 total steps and an input object"
            )
        frames.extend([action] * count)
    if not frames:
        raise ValueError("empty smoke.jsonl")
    return frames


def lookup(state, path):
    for key in path.split("."):
        if isinstance(state, list):
            if key.isdecimal():
                state = state[int(key)]
            else:
                state = next(
                    (e for e in state if isinstance(e, dict) and e.get("id") == key),
                    None,
                )
                if state is None:
                    raise KeyError(key)
        else:
            state = state[key]
    return state


def doctor():
    paths = {name: shutil.which(name) for name in ("cmake", "ffmpeg", "blender")}
    for name in ("adam", "fps/studio", "fps/fim"):
        path = ROOT / "build" / (name + (".exe" if os.name == "nt" else ""))
        paths[name] = str(path) if path.is_file() else None
    print(
        json.dumps(
            {
                "python": sys.version.split()[0],
                "paths": paths,
                "optional": ["ffmpeg", "blender", "fps/studio", "fps/fim"],
            }
        )
    )
    return int(not paths["cmake"] or not paths["adam"])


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


def log_tail(path, limit=800):
    """Fim do log do executável: é onde está o erro com arquivo e linha."""
    if not path.is_file():
        return ""
    return path.read_text(encoding="utf8", errors="replace").strip()[-limit:]


def check_project(args):
    folder = args.folder.resolve()
    out = args.out
    if out:
        out.mkdir(parents=True, exist_ok=False)
    else:
        (ROOT / "build").mkdir(exist_ok=True)
        out = Path(tempfile.mkdtemp(prefix="review-", dir=ROOT / "build"))
    report = {
        "version": 1,
        "ready": False,
        "human_review": "pending",
        "output": str(out.resolve()),
        "briefing": briefing_status(folder),
    }
    try:
        scene = read_json(folder / "scene.json")
        if not isinstance(scene, dict):
            raise TypeError("scene.json must contain an object")
        dim = scene.get("dimension", 2)
        if dim not in (2, 3):
            raise ValueError("unsupported dimension")
        exe = args.exe or ROOT / ("build/fps/studio" if dim == 3 else "build/adam")
        cmd = (
            [exe, "--play", folder]
            if dim == 3
            else [exe, "--game", folder, "--restricted", "--play"]
        )
        inputs = commands(folder)
        report.update(dimension=dim, frames=len(inputs))
        rows = [{"steps": 1, "input": i} for i in inputs]
        tape = "".join(json.dumps(row) + "\n" for row in rows)
        (out / "inputs.jsonl").write_text(tape)
        env = os.environ.copy()
        if sys.platform.startswith("linux"):
            env["SDL_VIDEODRIVER"] = "offscreen"
        original = []
        for attempt in ("trace", "replay"):
            if args.shot and attempt == "replay":
                shot = out.resolve() / ("review.png" if dim == 3 else "review.bmp")
                rows[-1]["shot"] = str(shot)
                tape = "".join(json.dumps(row) + "\n" for row in rows)
            with (out / (attempt + ".log")).open("w") as log:
                result = subprocess.run(
                    [*cmd, "--agent"],
                    check=False,
                    input=tape,
                    text=True,
                    stdout=subprocess.PIPE,
                    stderr=log,
                    timeout=60,
                    env=env,
                )
            states = result.stdout.splitlines()
            with (out / (attempt + ".jsonl")).open("w") as trace:
                for n, line in enumerate(states):
                    state = json.loads(line)
                    if (
                        not isinstance(state, dict)
                        or "error" in state
                        or state.get("frame") != scene.get("frame", 0) + n + 1
                    ):
                        raise ValueError(f"invalid state at step {n + 1}: {line[:160]}")
                    trace.write(json.dumps({"input": inputs[n], "state": state}) + "\n")
                    if attempt == "replay" and json.loads(original[n]) != state:
                        raise ValueError(f"replay divergence at frame {n + 1}")
            if result.returncode or len(states) != len(inputs):
                raise ValueError(
                    f"{attempt} failed at step {len(states) + 1}, see {attempt}.log:"
                    f"\n{log_tail(out / (attempt + '.log'))}"
                )
            if attempt == "trace":
                original = states
                write_json(out / "state.json", state)
        if args.shot and not shot.stat().st_size:
            raise ValueError("empty capture")
        expected = read_json(folder / "expected.json")
        if not isinstance(expected, dict) or not expected:
            raise ValueError("expected.json must contain assertions")
        for key, value in expected.items():
            try:
                actual = lookup(state, key)
            except (KeyError, TypeError, IndexError):
                raise ValueError(
                    f"{key}: expected {value!r}, but the final state has no such field"
                ) from None
            if actual != value or isinstance(actual, bool) != isinstance(value, bool):
                raise ValueError(f"{key}: expected {value!r}, got {actual!r}")
        report["ready"] = True
    except subprocess.TimeoutExpired:
        report["error"] = (
            "o executável não terminou em 60 s: passo ou desenho pesado demais\n"
            + log_tail(out / "trace.log")
        )
    except (
        OSError,
        ValueError,
        TypeError,
        KeyError,
        IndexError,
    ) as error:
        report["error"] = str(error)
    write_json(out / "report.json", report)
    print(json.dumps(report))
    return int(not report["ready"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    commands_parser = parser.add_subparsers(dest="cmd", required=True)
    commands_parser.add_parser("doctor")
    new = commands_parser.add_parser("new")
    new.add_argument("folder", type=Path)
    new.add_argument("--dim", choices=["2d", "3d"], default="2d")
    new.add_argument(
        "--canvas",
        action="store_true",
        help="compatibilidade: todo projeto 3D já usa draw.lua",
    )
    gate = new.add_mutually_exclusive_group()
    gate.add_argument(
        "--brief", type=Path, help="briefing preenchido (veja tools/brief.py)"
    )
    gate.add_argument(
        "--sem-briefing",
        action="store_true",
        help="somente testes automatizados e CI, nunca para o jogo de um usuário",
    )
    new.add_argument(
        "--template",
        choices=sorted(p.name for p in TEMPLATES.iterdir()),
        help="start from a complete playable genre template",
    )
    check = commands_parser.add_parser("check")
    check.add_argument("folder", type=Path)
    check.add_argument("--exe", type=Path)
    check.add_argument("--out", type=Path)
    check.add_argument("--shot", action="store_true")
    watch = commands_parser.add_parser("changes")
    watch.add_argument("trace", type=Path)
    watch.add_argument("field")
    args = parser.parse_args()
    try:
        if args.cmd == "doctor":
            sys.exit(doctor())
        if args.cmd == "new":
            if args.template and (args.canvas or args.dim == "3d"):
                parser.error("--template already defines the dimension")
            if args.canvas and args.dim != "3d":
                parser.error("--canvas requires --dim 3d")
            # A trava vem antes de qualquer escrita em disco.
            if args.brief:
                answers = brief.load(args.brief)
            elif args.sem_briefing:
                answers = {"versao": brief.VERSION, "sem_briefing": True}
            else:
                parser.error(
                    "jogo novo exige briefing. Pergunte ao usuário o que ele ainda não "
                    "disse, grave as respostas e passe --brief ARQUIVO.\n\n"
                    + brief.questions(brief.QUESTIONS)
                    + "\n\nEsqueleto: python3 tools/brief.py modelo build/briefing.json"
                    + "\nFluxo: .agents/skills/adam-briefing/SKILL.md"
                )
            if args.template:
                create_from(args.folder, args.template)
            elif args.dim == "3d":
                create3(args.folder)
            else:
                create(args.folder)
            (args.folder / "brief.json").write_text(
                json.dumps(answers, indent=2, ensure_ascii=False) + "\n",
                encoding="utf8",
            )
            print(f'python3 tools/adam.py check "{args.folder}"')
        elif args.cmd == "check":
            sys.exit(check_project(args))
        else:
            changes(args.trace, args.field)
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))
