"""Monta o pacote de quem faz jogos: pacote.py BUILD DESTINO, com um build release pronto.

Vai o executável, o compilador de shaders, os shaders da engine e a documentação. Sai uma pasta e,
ao lado, o arquivo dela: .tar.gz no Linux, .zip no Windows."""
import shutil
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
build, destino = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
if destino.exists():
    sys.exit(f"{destino} já existe")
windows = (build / "adam.exe").exists()
destino.mkdir(parents=True)

programa = "adam.exe" if windows else "adam"
shutil.copy2(build / programa, destino / programa)
slang = build / "_deps/slang-src"
# O slangc só precisa do compilador e do que gera SPIR-V.
partes = [f"bin/{n}" for n in ("slangc.exe", "slang.dll", "slang-compiler.dll", "slang-glslang.dll", "slang-rt.dll")] \
    if windows else ["bin/slangc", "lib/libslang-compiler.so*", "lib/libslang-glslang*", "lib/libslang-rt.so*"]
for parte in partes:
    achados = list(slang.glob(parte)) or sys.exit(f"falta {parte} no Slang")
    for arquivo in achados:
        alvo = destino / "slang" / arquivo.relative_to(slang)
        alvo.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(arquivo, alvo, follow_symlinks=False)
shutil.copy2(slang / "LICENSE", destino / "slang/LICENSE")
shutil.copytree(RAIZ / "src/render/shaders", destino / "src/render/shaders")
(destino / "shaders.txt").write_text(f"slang/bin/{'slangc.exe' if windows else 'slangc'}\nsrc\n", encoding="utf8")
shutil.copy2(build / "licencas/licencas.txt", destino / "licencas.txt")
for nome in ("LICENSE", "README.md"):
    shutil.copy2(RAIZ / nome, destino / nome)
shutil.copytree(RAIZ / "docs", destino / "docs")
print(shutil.make_archive(str(destino), "zip" if windows else "gztar", destino.parent, destino.name))
