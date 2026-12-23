"""Confere .agents/skills com skills-lock.json, com o mesmo hash da ferramenta skills.

As skills próprias da Adam ficam em LOCAIS e não têm entrada no lock; assim uma
atualização das skills de terceiros não as sobrescreve.
"""
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCAIS = {"adam-briefing", "router", "verify",
          "audio-design", "camera-systems", "game-feel", "game-visuals",
          "input-systems", "level-design", "platformer", "save-systems"}


def folder_hash(folder):
    files = [p for p in folder.rglob("*") if p.is_file()
             and p.name != "metadata.json" and "__pycache__" not in p.parts]
    digest = hashlib.sha256()
    for path in sorted(files, key=lambda p: p.relative_to(folder).as_posix().encode()):
        data = path.read_bytes()
        if b"\0" not in data:
            data = data.replace(b"\r\n", b"\n")
        name = path.relative_to(folder).as_posix().encode()
        digest.update(name + b"\0" + str(len(data)).encode() + b"\0" + data)
    return digest.hexdigest()


def main():
    lock = json.loads((ROOT / "skills-lock.json").read_text(encoding="utf8"))["skills"]
    base = ROOT / ".agents/skills"
    found = {p.name for p in base.iterdir() if p.is_dir()}
    errors = [f"{n}: na pasta, mas fora do lock" for n in sorted(found - set(lock) - LOCAIS)]
    errors += [f"{n}: no lock, mas sem pasta" for n in sorted(set(lock) - found)]
    errors += [f"{n}: skill própria não deve estar no lock" for n in sorted(LOCAIS & set(lock))]
    errors += [f"{n}: conteúdo diferente do lock" for n in sorted(found & set(lock) - LOCAIS)
               if folder_hash(base / n) != lock[n]["computedHash"]]
    print("\n".join(errors) or f"{len(lock)} skills de terceiros conferem com o lock")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
