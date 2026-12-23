"""Grava em MP4, com som, a partida de uma fita. Usa ffmpeg e não abre janela.

    python3 tools/movie.py ../adam-jogos/nome build/nome.mp4 [--tape fita.jsonl]
"""

import argparse
import json
import subprocess
import tempfile
from pathlib import Path

from adam import executable, read_tape

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("folder", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--tape", type=Path)
parser.add_argument("--exe", type=Path)
parser.add_argument("--scale", type=int, default=1)
args = parser.parse_args()
if args.output.exists():
    parser.error(f"já existe: {args.output}")
frames = read_tape(args.tape or args.folder / "smoke.jsonl")
frames += [{}] * (len(frames) % 2)  # 30 imagens por segundo: uma a cada dois passos

with tempfile.TemporaryDirectory() as tmp:
    picture, sound, silent = (Path(tmp) / n for n in ("quadro.bmp", "som.wav", "mudo.mp4"))
    encoder = subprocess.Popen(
        ["ffmpeg", "-loglevel", "error", "-f", "image2pipe", "-framerate", "30", "-c:v", "bmp", "-i", "-",
         "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2", "-c:v", "libx264", "-crf", "17", "-pix_fmt", "yuv420p",
         str(silent)], stdin=subprocess.PIPE)
    agent = subprocess.Popen(
        [str(executable(args.exe)), str(args.folder), "--agent", "--scale", str(args.scale), "--wav", str(sound)],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, encoding="utf8")
    for a, b in zip(frames[::2], frames[1::2]):
        for command in ({"steps": 1, "input": a, "get": []}, {"steps": 1, "input": b, "get": [], "shot": str(picture)}):
            print(json.dumps(command), file=agent.stdin, flush=True)
            reply = json.loads(agent.stdout.readline())
            if "error" in reply:
                raise SystemExit(reply["error"])
        encoder.stdin.write(picture.read_bytes())
    agent.stdin.close()
    encoder.stdin.close()
    if agent.wait() or encoder.wait():
        raise SystemExit("a gravação falhou")
    subprocess.run(["ffmpeg", "-loglevel", "error", "-n", "-i", str(silent), "-i", str(sound), "-c:v", "copy",
                    "-c:a", "aac", "-shortest", "-movflags", "+faststart", str(args.output)], check=True)
print(json.dumps({"steps": len(frames), "output": str(args.output)}))
