#!/usr/bin/env python3
"""Compila os shaders do palco (src/media/palco) e do 2D (src/media/tela, com o prefixo tela_) para palco/spv/.

Precisa do glslc (pacote shaderc). Os .spv ficam no repositório para que compilar a engine não
dependa dele. Use --check para conferir se estão em dia.
"""
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = pathlib.Path(__file__).resolve().parent.parent / "src/media/palco"
VARIANTS = [("cartao.frag", "cartao_sombra.frag", ["-DMINI"]),
            ("cartao.frag", "cartao_fundo.frag", ["-DMINI", "-DDEPTH"])]


def main() -> int:
    check = "--check" in sys.argv
    jobs = [(p.name, p.name, []) for p in sorted(HERE.glob("*.vert")) + sorted(HERE.glob("*.frag"))]
    jobs += VARIANTS
    jobs += [(f"../tela/{p.name}", f"tela_{p.name}", []) for p in sorted((HERE.parent / "tela").glob("*.frag"))]
    (HERE / "spv").mkdir(exist_ok=True)

    def build(job):
        source, name, flags = job
        with tempfile.TemporaryDirectory() as folder:
            out = pathlib.Path(folder) / "o.spv"
            r = subprocess.run(["glslc", "-O", "-I", str(HERE), "-I", str(HERE.parent.parent / "third_party/smaa"), *flags, str(HERE / source), "-o", str(out)],
                               capture_output=True, text=True)
            if r.returncode:
                return name, r.stderr
            target = HERE / "spv" / f"{name}.spv"
            new = out.read_bytes()
            if target.exists() and target.read_bytes() == new:
                return name, None
            if check:
                return name, "desatualizado: rode python3 tools/shaders.py"
            target.write_bytes(new)
            return name, None

    with ThreadPoolExecutor() as pool:
        bad = [(n, e) for n, e in pool.map(build, jobs) if e]
    for name, error in bad:
        print(f"{name}: {error}")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
