"""Som sem alto-falante, gravado com --wav: arquivos, sínteses, grupos e balanço."""

import math
import struct
import wave

from support import adam, game, write


def samples(folder, frames):
    tape(folder, frames)
    with wave.open(str(folder / "som.wav")) as w:
        return struct.unpack(f"<{frames * 1600}h", w.readframes(frames * 800))[::2]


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

    # Camadas: a segunda faixa entra depois e continua alinhada; laço recomeça do ponto pedido.
    def sound(name, value, n=48000):
        with wave.open(str(folder / "assets" / name), "wb") as w:
            w.setparams((1, 2, 48000, 0, "NONE", ""))
            w.writeframes(struct.pack(f"<{n}h", *[int(value(i)) for i in range(n)]))

    pulse = lambda i: 12000 if i % 12000 < 400 else 0
    sound("calma.wav", pulse), sound("luta.wav", pulse)
    write(folder, rules=at((0, 'adam.loop(s, "tema", {layers={calma=1, luta=0}, fade=0})'),
                           (30, 's.loops.tema.layers = {calma=0, luta=1} s.loops.tema.fade = 0.5')))
    tapes = samples(folder, 120)
    beats = [i for i in range(1, len(tapes)) if tapes[i] > 3000 >= tapes[i - 1]]
    assert len(beats) == 7 and all(abs(b - a - 12000) <= 2 for a, b in zip(beats, beats[1:])), beats
    assert all(tapes[b + 100] > 11000 for b in beats), "a troca não muda o volume da soma"
    sound("intro.wav", lambda i: 12000 if i < 24000 else 3000)
    write(folder, rules=at((0, 'adam.loop(s, "tema", {key="intro", from=0.5, fade=0})'), (110, 'adam.loop(s, "tema")')))
    heard = tape(folder, 150)
    assert heard[20][0] > .3 and .05 < heard[70][0] < .12 and .05 < heard[100][0] < .12 and max(heard[145]) == 0

    # O laço volta depois de um save, porque mora no estado.
    save, one = folder / "s.json", folder / "um.wav"
    adam(folder, "--agent", lines=[{"steps": 50, "save": str(save)}])
    adam(folder, "--agent", "--wav", one, lines=[{"load": str(save), "steps": 30}])
    with wave.open(str(one)) as w:
        assert max(struct.unpack("<48000h", w.readframes(24000))) > 2000

    # Abafar tira o agudo, eco deixa cauda, reduzir volta sozinho.
    sound("agudo.wav", lambda i: 9000 * math.sin(i * 2 * math.pi * 6000 / 48000))
    write(folder, rules=at((0, 'adam.loop(s, "a", {key="agudo", fade=0})'), (30, 'adam.mix(s, "music", {muffle=1})'),
                           (60, 'adam.mix(s, "music", {muffle=0}) adam.duck(s, "music", 0.1, 0.5)')))
    heard = tape(folder, 120)
    assert heard[45][0] < heard[20][0] * .05 and heard[64][0] < heard[20][0] * .4
    assert abs(heard[110][0] - heard[20][0]) < .02
    write(folder, rules=at((0, 'adam.mix(s, "sfx", {echo=1})'), (5, 'adam.play(s, "bip")')))
    heard = tape(folder)
    assert heard[20][0] > .01 > heard[59][0], "a sala continua depois do som"

    # Nada estoura, o mesmo som não se soma e a lista não repete.
    write(folder, rules=at((5, 'for i=1,30 do adam.play(s, "agudo") adam.tone(s, 200+i, {wave="square", duration=0.5}) end')))
    assert max(abs(v) for v in samples(folder, 40)) <= 32113
    write(folder, rules=at((5, 'adam.play(s, "agudo")')))
    alone = tape(folder)[20][0]
    write(folder, rules=at((5, 'for i=1,9 do adam.play(s, "agudo") end')))
    assert abs(tape(folder)[20][0] - alone) < .001
    sound("grave.wav", lambda i: 2000, 2400), sound("alto.wav", lambda i: 12000, 2400)
    write(folder, rules='function step(s) if s.frame % 6 == 0 then adam.play(s, {"grave", "alto"}) end return s end')
    levels = [heard[0] > .2 for heard in tape(folder)[1::6]]
    assert all(a != b for a, b in zip(levels, levels[1:])), levels
    write(folder, rules='function step(s) if s.frame % 6 == 0 then adam.play(s, "grave", {vary=0.5}) end return s end')
    assert len({round(heard[0], 4) for heard in tape(folder)[1::6]}) > 5

    (folder / "assets" / "ruim.ogg").write_bytes(b"nada")
    adam(folder, "--headless", "--frames", 1, fail="ruim.ogg")
