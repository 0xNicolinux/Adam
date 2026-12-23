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
    (game / "shared.lua").write_text("return {height=17}")
    (game / "game.lua").write_text("""
local m=require("shared")
function step(s,i)
  assert(m==require("shared") and m.height==17 and not package)
  return s
end""")
    run(cli)
    for name, message in [("../escape", "invalid local module"),
                          ("cycle", "circular module"), ("binary", "binary")]:
        (game / "cycle.lua").write_text('return require("cycle")')
        (game / "binary.lua").write_bytes(b"\x1bLua")
        (game / "game.lua").write_text(f'require("{name}")')
        run(cli, fail=message)
    (game / "game.lua").write_text('function step(s) s.sounds={{wave="saw",duration=99}} return s end')
    run(cli, fail="invalid synth parameters")
