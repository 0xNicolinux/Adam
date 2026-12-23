"""Som sem alto-falante, gravado com --wav: arquivos, sínteses, grupos e balanço."""

import math
import struct
import wave

from support import adam, game, write


def tape(folder, frames=60):
    """Volume (RMS) de cada quadro, esquerda e direita."""
    path = folder / "som.wav"
    adam(folder, "--headless", "--frames", frames, "--wav", path)
    with wave.open(str(path)) as w:
        assert (w.getframerate(), w.getnchannels(), w.getsampwidth()) == (48000, 2, 2)
        assert w.getnframes() == frames * 800
        data = struct.unpack(f"<{frames * 1600}h", w.readframes(frames * 800))
    rms = lambda part: math.sqrt(sum(v * v for v in part) / len(part)) / 32768
    return [(rms(data[n * 1600:(n + 1) * 1600:2]), rms(data[n * 1600 + 1:(n + 1) * 1600:2])) for n in range(frames)]


def at(*pairs):
    return "function step(s) " + " ".join(f"if s.frame == {f} then {c} end" for f, c in pairs) + " return s end"


with game() as folder:
    with wave.open(str(folder / "assets" / "bip.wav"), "wb") as w:
        w.setparams((1, 2, 48000, 0, "NONE", ""))
        w.writeframes(struct.pack("<4800h", *[int(16000 * math.sin(n / 10)) for n in range(4800)]))

    write(folder, rules=at((10, 'adam.play(s, "bip")')))
    heard = tape(folder)
    assert max(heard[5]) == 0 and heard[12][0] > .2 and max(heard[30]) == 0, "bip dura 6 quadros"

    write(folder, rules=at((0, 'adam.play(s, "bip.wav", {loop=true, group="musica", pan=-1})'),
                           (20, 'adam.mix(s, "musica", 0.5)'), (40, 'adam.hush(s, "musica")')))
    heard = tape(folder)
    assert heard[15][0] > .2 and heard[15][1] < .001, "pan à esquerda"
    assert abs(heard[30][0] / heard[15][0] - .5) < .05, "volume do grupo"
    assert max(heard[45]) == 0, "hush"

    for kind in ("sine", "triangle", "square", "saw", "noise"):
        write(folder, rules=at((0, f'adam.tone(s, 440, {{wave="{kind}", duration=0.5, volume=0.5}})')))
        heard = tape(folder)
        assert .1 < heard[10][0] < .55 and max(heard[40]) == 0, (kind, heard[10])

    (folder / "assets" / "ruim.ogg").write_bytes(b"nada")
    adam(folder, "--headless", "--frames", 1, fail="ruim.ogg")
