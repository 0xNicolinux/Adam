"""docs/campos.md está em dia, e docs/api.md fala de toda função que as regras têm."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.exit(1) if subprocess.run([sys.executable, ROOT / "scripts/campos.py", "--conferir"]).returncode else None
fonte = "".join(p.read_text(encoding="utf8") for p in sorted((ROOT / "src/script").glob("*_api.cpp")))
nomes = set()
for lista in re.findall(r"luaL_Reg functions\[\] = \{(.*?)\};", fonte, re.S):
    nomes |= set(re.findall(r'\{"(\w+)"', lista))
nomes |= set(re.findall(r'lua_pushc(?:function|closure)\(L, \w+, "(\w+)"', fonte))
nomes |= set(re.findall(r'\bname == "(alive|destroy|has|add|remove)"', fonte))
assert {"spawn", "cast", "after", "play", "marks", "near", "add"} <= nomes, nomes
api = (ROOT / "docs/api.md").read_text(encoding="utf8")
faltam = sorted(n for n in nomes if not re.search(rf"\b{n}\(", api))
assert not faltam, f"docs/api.md não fala de: {', '.join(faltam)}"
