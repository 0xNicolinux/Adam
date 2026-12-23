"""Filma ou fotografa a partida de uma fita, sem abrir janela. Usa ffmpeg.

    python3 tools/movie.py ../adam-jogos/nome build/nome.mp4               # vídeo com som
    python3 tools/movie.py ../adam-jogos/nome build/nome.png --every 60    # folha: um quadro por segundo

O desenho é dividido entre processos: cada um repete as regras até o seu trecho e só então desenha.
"""

import argparse
import json
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from itertools import groupby
from pathlib import Path

from adam import CORES, executable, play, read_tape


def pictures(exe, folder, frames, wanted, scale, shot):
    """Captura em BMP os quadros pedidos (contados a partir de 1), em ordem."""
    agent = subprocess.Popen([str(exe), str(folder), "--agent", "--scale", str(scale)],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE, encoding="utf8")
    try:
        done = 0
        for frame in wanted:
            for entry, run in groupby(frames[done:frame]):
                ask(agent, {"steps": len(list(run)), "input": entry, "get": []})
            done = frame
            ask(agent, {"shot": str(shot), "get": []})
            yield shot.read_bytes()
    finally:
        agent.stdin.close()
        agent.wait()
        agent.stdout.close()


def ask(agent, command):
    print(json.dumps(command), file=agent.stdin, flush=True)
    reply = json.loads(agent.stdout.readline() or '{"error": "a engine fechou"}')
    if "error" in reply:
        raise SystemExit(reply["error"])


def ffmpeg(*options, pictures=None):
    """Roda o ffmpeg; com pictures, manda as imagens pela entrada padrão."""
    command = ["ffmpeg", "-loglevel", "error", "-y", *map(str, options)]
    if pictures is None:
        return subprocess.run(command, check=True)
    process = subprocess.Popen(command, stdin=subprocess.PIPE)
    try:
        for data in pictures:
            process.stdin.write(data)
    finally:
        process.stdin.close()
        if process.wait():
            raise SystemExit("o ffmpeg falhou")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=Path)
    parser.add_argument("output", type=Path, help=".mp4 grava vídeo; .png monta a folha")
    parser.add_argument("--tape", type=Path)
    parser.add_argument("--exe", type=Path)
    parser.add_argument("--scale", type=int, default=1)
    parser.add_argument("--jobs", type=int, default=max(1, CORES // 2), help="processos (padrão: metade dos núcleos)")
    parser.add_argument("--every", type=int, default=60, help="folha: passos entre um quadro e outro")
    parser.add_argument("--from", dest="start", type=int, default=1, help="folha: primeiro quadro")
    parser.add_argument("--cols", type=int, default=4, help="folha: colunas")
    parser.add_argument("--width", type=int, default=480, help="folha: largura de cada quadro")
    args = parser.parse_args()
    video = args.output.suffix.lower() == ".mp4"
    if args.output.exists():
        parser.error(f"já existe: {args.output}")
    if not video and args.output.suffix.lower() != ".png":
        parser.error("a saída termina em .mp4 ou .png")
    if min(args.jobs, args.every, args.start, args.cols) < 1:
        parser.error("--jobs, --every, --from e --cols começam em 1")
    exe = executable(args.exe)
    tape = args.tape or args.folder / "smoke.jsonl"
    try:
        frames = read_tape(tape)
    except ValueError as error:
        parser.error(str(error))
    # O vídeo tem 30 imagens por segundo: uma a cada dois passos.
    wanted = list(range(2, len(frames) + 1, 2) if video else range(args.start, len(frames) + 1, args.every))
    if not wanted:
        parser.error("a fita acaba antes do primeiro quadro pedido")
    if not video and len(wanted) > 200:
        parser.error(f"seriam {len(wanted)} quadros; aumente --every")
    size = -(-len(wanted) // min(args.jobs, len(wanted)))
    parts = [wanted[n:n + size] for n in range(0, len(wanted), size)]

    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)

        def part(number):
            images = pictures(exe, args.folder, frames, parts[number], args.scale, tmp / f"{number}.bmp")
            source = ("-f", "image2pipe", "-framerate", 30, "-c:v", "bmp", "-i", "-")
            if video:
                ffmpeg(*source, "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2", "-c:v", "libx264", "-threads", 2,
                       "-crf", 17, "-pix_fmt", "yuv420p", tmp / f"{number}.mp4", pictures=images)
            else:
                ffmpeg(*source, "-vf", f"scale={args.width}:-1:flags=area", "-start_number", number * size,
                       tmp / "q%05d.png", pictures=images)

        with ThreadPoolExecutor(len(parts) + 1) as pool:
            sound = pool.submit(play, exe, args.folder, "--replay", tape, "--wav", tmp / "som.wav") if video else None
            list(pool.map(part, range(len(parts))))
            if sound:
                sound.result()
        if video:
            (tmp / "lista.txt").write_text("".join(f"file '{n}.mp4'\n" for n in range(len(parts))))
            ffmpeg("-f", "concat", "-i", tmp / "lista.txt", "-i", tmp / "som.wav", "-c:v", "copy", "-c:a", "aac",
                   "-shortest", "-movflags", "+faststart", args.output)
        else:
            cols = min(args.cols, len(wanted))
            ffmpeg("-start_number", 0, "-i", tmp / "q%05d.png", "-frames:v", 1, "-vf",
                   f"tile={cols}x{-(-len(wanted) // cols)}:padding=4:color=gray", args.output)
    print(json.dumps({"steps": len(frames), "output": str(args.output), **({} if video else {"frames": wanted})}))


if __name__ == "__main__":
    main()
