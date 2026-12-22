"""O modo --restricted não dá arquivos, processo nem laço infinito às regras."""

import sys
import tempfile

from support import fixture, run

exe = sys.argv[1]

with tempfile.TemporaryDirectory() as tmp:
    game = fixture("pong", tmp)
    cli = [exe, "--restricted", "--game", game, "--headless", "--frames", "1"]
    for code, message in [
        ("while true do end", "instruction limit"),
        ("os.execute('exit')", "os"),
        ("io.open('x')", "io"),
        ("math.random()", "random"),
        ("dofile('x')", "dofile"),
        ("load('return 1')()", "load"),
    ]:
        (game / "game.lua").write_text(f"function step(s,i) {code} return s end")
        run(cli, fail=message)
    (game / "game.lua").write_bytes(b"\x1bLua")
    run(cli, fail="binary")
