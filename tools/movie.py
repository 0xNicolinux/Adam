"""Render a Adam input tape at 30 fps with FFmpeg, without a desktop window."""

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from adam import ROOT, commands

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("folder", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--tape", type=Path)
parser.add_argument("--exe", type=Path)
args = parser.parse_args()
folder = args.folder.resolve()
is3d = json.loads((folder / "scene.json").read_text()).get("dimension") == 3
exe = args.exe or ROOT / ("build/fps/studio" if is3d else "build/adam")
cmd = [exe, "--play", folder] if is3d else [exe, "--game", folder, "--restricted", "--play"]
actions = commands(folder, args.tape)
env = os.environ.copy()
if sys.platform.startswith("linux"):
    env["SDL_VIDEODRIVER"] = "offscreen"
if args.output.exists():
    parser.error("output exists")
with tempfile.TemporaryDirectory() as temp:
    ext = "png" if is3d else "bmp"
    path = Path(temp) / ("frame." + ext)
    encoder = [
        "ffmpeg",
        "-loglevel",
        "error",
        "-n",
        "-f",
        "image2pipe",
        "-framerate",
        "30",
        "-vcodec",
        ext,
        "-i",
        "-",
        "-c:v",
        "libx264",
        "-crf",
        "17",
        "-pix_fmt",
        "yuv420p",
        "-movflags",
        "+faststart",
        args.output,
    ]
    with (
        subprocess.Popen(
            [*cmd, "--agent"],
            env=env,
            text=True,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        ) as agent,
        subprocess.Popen(encoder, stdin=subprocess.PIPE) as video,
    ):
        for index, action in enumerate(actions, 1):
            row = {"steps": 1, "input": action}
            if index % 2 == 0 or index == len(actions):
                row["shot"] = str(path)
            print(json.dumps(row), file=agent.stdin, flush=True)
            state = json.loads(agent.stdout.readline())
            if "error" in state:
                raise RuntimeError(state["error"])
            if "shot" in row:
                video.stdin.write(path.read_bytes())
                path.unlink()
        video.stdin.close()
        agent.stdin.close()
        if video.wait() or agent.wait():
            raise SystemExit("render failed")
print(
    json.dumps(
        {"steps": len(actions), "output": str(args.output), "frame": state["frame"]}
    )
)
