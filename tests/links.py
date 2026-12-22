"""Links relativos dos .md precisam existir num clone limpo."""

import re
import subprocess
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[1]
# Fora do Git: não contam mesmo quando existem na máquina.
LOCAL = {".git", "build", "games", "__pycache__"}
LINK = re.compile(r"\]\(\s*<?([^)<>\s]+)>?(?:\s+\"[^\"]*\")?\s*\)")
CODE = re.compile(r"^(```|~~~).*?^\1\s*$|`[^`\n]*`", re.DOTALL | re.MULTILINE)


def versioned():
    """Arquivos que um clone teria, relativos à raiz."""
    if (ROOT / ".git").exists():
        out = subprocess.run(
            ["git", "ls-files", "-co", "--exclude-standard", "-z"],
            cwd=ROOT,
            capture_output=True,
            text=True,
            check=True,
        ).stdout
        return {Path(name) for name in out.split("\0") if name and (ROOT / name).exists()}
    return {
        p.relative_to(ROOT)
        for p in ROOT.rglob("*")
        if p.is_file() and not LOCAL.intersection(p.relative_to(ROOT).parts)
    }


files = versioned()
known = {ROOT / f for f in files} | {ROOT / d for f in files for d in f.parents}
broken = []
for doc in sorted(f for f in files if f.suffix == ".md"):
    text = CODE.sub("", (ROOT / doc).read_text(encoding="utf8"))
    for target in LINK.findall(text):
        if re.match(r"[a-z][a-z0-9+.-]*:|#", target, re.IGNORECASE):
            continue
        path = unquote(target.split("#")[0])
        if (ROOT / doc.parent / path).resolve() not in known:
            broken.append(f"{doc}: {target}")
assert not broken, "links quebrados:\n" + "\n".join(broken)
