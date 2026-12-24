"""Palco: luz, sombra, figura, material e repetição. Só roda onde há uma placa com Vulkan."""

import json
import random
import struct
import subprocess
import sys
import zlib

from support import EXE, ROOT, adam, agent, game, needs_board, picture, write

SCENE = {"screen": {"w": 320, "h": 180, "stage": True}}
CARD = {"bloco": ["quadro", 0, 0, 32, 32, 16, 32, 8, 0]}
LOOK = "look={bloom=0, grain=0, vignette=0, sharpen=0}"


def draws(sun, body, more=""):
    return f"""function draw(s)
      stage({{time=0, camera={{x=0, y=6, z=30, focal=240, shutter=0}}, sun={{dir={{0.5, 0.6, 0.6}}, power={sun}, disc=0}},
        {more} {LOOK}}}, function()
        terrain("chao", function()
          local x, z, h, w = {{}}, {{}}, {{}}, {{}}
          for i = 0, 40 do x[#x + 1] = -40 + i * 2 end
          for i = 0, 30 do z[#z + 1] = 20 - i * 2 end
          for i = 1, #x * #z do h[i] = 0 w[i] = 1 end
          return {{x=x, z=z, h=h, layers={{"chao"}}, weights={{w}}, size={{8}}}}
        end)
        {body}
      end)
      box(0, 0, 20, 20, 0xff0000)
    end"""


def png(path, w, h, color):
    def part(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = (b"\0" + bytes(color) * w) * h
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                     + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b""))


with game(SCENE) as folder:
    write(folder, draw="function draw(s) stage({}, function() end) end")
    probe = subprocess.run([EXE, str(folder), "--headless", "--frames", "1", "--shot", str(folder / "a.bmp")],
                           capture_output=True, encoding="utf8", timeout=60)
    needs_board(probe.stderr)
    assert probe.returncode == 0, probe.stderr

    a = folder / "assets"
    png(a / "chao.png", 1024, 1024, (150, 150, 150)), png(a / "chao_n.png", 1024, 1024, (128, 128, 200))
    png(a / "quadro.png", 32, 32, (40, 200, 40))
    (a / "teste_mapa.json").write_text(json.dumps(CARD))
    body = 'card("teste", "bloco", 0, 0, 0, {scale=3})'

    # O sol ilumina, a figura aparece com a cor dela e o HUD fica por cima, sem luz.
    day = picture(folder, draws(3, body))
    assert day(10, 10) == (255, 0, 0)
    r, g, b = day(160, 90)
    assert g > r + 40 and g > b + 40, ("figura", r, g, b)
    assert all(day(x, 90)[1] > 120 for x in range(147, 174, 4)), "a figura não faz sombra nela mesma"
    night = picture(folder, draws(0.2, body))
    assert sum(day(290, 120)) > sum(night(290, 120)) + 60, "mais sol, mais luz no chão"

    # A sombra da figura cai para o lado oposto ao sol: menos luz do que sem a figura.
    bare = picture(folder, draws(3, ""))
    darker = [(x, y) for x in range(126, 144, 2) for y in range(98, 108, 2) if sum(bare(x, y)) - sum(day(x, y)) > 40]
    assert darker, "falta a sombra da figura no chão"

    # Imagem já iluminada não muda com o sol.
    lit = 'card("teste", "bloco", 0, 0, 0, {scale=3, light=1, shadow=false})'
    x, y = picture(folder, draws(3, lit))(160, 90), picture(folder, draws(0.2, lit))(160, 90)
    assert max(abs(p - q) for p, q in zip(x, y)) <= 3, (x, y)

    # Folha comprimida para a placa (tools/folhas.py): ocupa o lugar do PNG e dá quase a mesma imagem.
    packer = ROOT / "tools/folhas.py"
    rows = random.Random(3)
    spots = b"".join(b"\0" + b"".join(bytes((40 + rows.randrange(12), 190 + rows.randrange(20), 40)) for _ in range(32)) for _ in range(32))
    head = (a / "quadro.png").read_bytes()
    at = head.index(b"IDAT") - 4
    data = zlib.compress(spots)
    (a / "quadro.png").write_bytes(head[:at] + struct.pack(">I", len(data)) + b"IDAT" + data + struct.pack(">I", zlib.crc32(b"IDAT" + data))
                                   + head[-12:])
    before = picture(folder, draws(3, body))
    kept = folder / "originais"
    subprocess.run([sys.executable, str(packer), str(a), "--guardar", str(kept)], check=True, capture_output=True, timeout=120)
    assert (a / "quadro.bc7").is_file() and not (a / "quadro.png").exists() and (kept / "quadro.png").is_file()
    after = picture(folder, draws(3, body))
    for x, y in ((160, 90), (150, 84), (168, 98), (290, 120)):
        assert max(abs(p - q) for p, q in zip(before(x, y), after(x, y))) <= 12, (x, y, before(x, y), after(x, y))

    # Malha livre: aparece com a matéria do chão, e o arquivo cortado é recusado com o nome dele.
    corners = [(-6, 0, 2), (6, 0, 2), (6, 12, 2), (-6, 12, 2)]
    points = b"".join(struct.pack("<3f4b8B", *p, 0, 0, 127, 0, 255, *[0] * 7) for p in corners)
    name = b"chao"
    solid = b"MALHA1\0\0" + struct.pack("<3IfI", 1, 4, 6, 8, len(name)) + name + points + struct.pack("<6I", 0, 2, 1, 0, 3, 2)
    (a / "muro.malha").write_bytes(solid)
    wall, empty = picture(folder, draws(3, 'solid("muro")')), picture(folder, draws(3, ""))
    assert sum(abs(p - q) for p, q in zip(wall(160, 86), empty(160, 86))) > 40, (wall(160, 86), empty(160, 86))
    assert max(abs(p - q) for p, q in zip(wall(20, 86), empty(20, 86))) <= 3, "a malha saiu do lugar"
    # Com sight, o muro se abre na frente de quem a câmera segue. preload no quadro anterior não muda a imagem.
    def seen(sight):
        return draws(3, 'solid("muro")').replace("camera={", "camera={" + sight, 1)
    opened, far = (picture(folder, seen(f"sight={{x=0, y=3, z=-30, r={r}}},")) for r in (4, 0))
    assert bytes(far.data) == bytes(wall.data) != bytes(opened.data)
    (a / "muro.malha").write_bytes(solid[:-8])
    write(folder, draw=draws(3, 'solid("muro")'))
    adam(folder, "--headless", "--frames", "1", "--shot", folder / "a.bmp", fail="malha cortada: muro")

    # Redemoinho: tem corpo no meio, nada fora dele, e o que está na frente o corta.
    twist = 'vortex(0, 0, 0, 40, 4, 0xff8040, {density=2, top=5, skirt=0})'
    column = picture(folder, draws(3, twist))
    assert sum(abs(p - q) for p, q in zip(column(160, 86), empty(160, 86))) > 40, (column(160, 86), empty(160, 86))
    assert max(abs(p - q) for p, q in zip(column(20, 86), empty(20, 86))) <= 3, "o redemoinho vazou"
    ahead = picture(folder, draws(3, twist + ' card("teste", "bloco", 0, 4, 12, {scale=2})'))
    alone = picture(folder, draws(3, 'card("teste", "bloco", 0, 4, 12, {scale=2})'))
    assert max(abs(p - q) for p, q in zip(ahead(160, 90), alone(160, 90))) <= 30, (ahead(160, 90), alone(160, 90))

    # Predefinições: Alta é a imagem de referência, a leve muda o custo e não a cena, e sem sombra não há sombra.
    def chosen(**video):
        write(folder, scene={**SCENE, "persist": {"settings": {"video": video}}})
        return picture(folder, draws(3, body + ' vortex(9, 0, -9, 20, 2, 0xffffff)', "water={level=-2}, clouds={base=60, top=120},"))
    plain, high, low, ultra = chosen(), chosen(preset="alta"), chosen(preset="minima"), chosen(preset="ultra", scale=1.5)
    assert plain.data == high.data
    for other in (low, ultra):
        assert all(abs(p - q) < 45 for x, y in ((160, 90), (290, 120), (20, 86)) for p, q in zip(high(x, y), other(x, y)))
    assert max(abs(sum(chosen(shadows=0)(x, y)) - sum(high(x, y))) for x, y in darker) > 40, "a sombra não desligou"
    # Antisserrilhado: cada modo suaviza a beirada da figura inclinada e não mexe no resto. Os valores antigos seguem valendo.
    def tilted(**video):
        write(folder, scene={**SCENE, "persist": {"settings": {"video": video}}})
        return picture(folder, draws(3, 'card("teste", "bloco", 0, 0, 0, {scale=3, angle=0.3})'))
    def steps(shot):
        row = lambda y: [sum(shot(x, y)) for x in range(120, 200)]
        return sum(max(abs(a - b) for a, b in zip(row(y), row(y)[1:])) for y in range(70, 100, 3))
    modes = [tilted(aa=n) for n in range(5)]
    assert len({bytes(m.data) for m in modes}) == 5, "dois modos deram a mesma imagem"
    assert all(steps(m) < steps(modes[0]) - 40 for m in modes[1:]), [steps(m) for m in modes]
    assert all(abs(p - q) <= 6 for m in modes[1:] for x, y in ((160, 88), (290, 120)) for p, q in zip(m(x, y), modes[0](x, y)))
    assert tilted(aa=False).data == modes[0].data and tilted(aa=True).data == modes[3].data
    # Menos pixels por dentro: a saída tem o mesmo tamanho, as cores ficam e o temporal devolve a borda que falta.
    small = {n: tilted(aa=n, scale=0.5) for n in (0, 1, 3, 4)}
    assert all((m.w, m.h) == (modes[0].w, modes[0].h) for m in small.values())
    assert all(abs(p - q) <= 8 for m in small.values() for x, y in ((160, 88), (290, 120)) for p, q in zip(m(x, y), modes[0](x, y)))
    def distance(shot):
        return sum(abs(p - q) for x in range(120, 200) for y in range(66, 104) for p, q in zip(shot(x, y), modes[3](x, y)))
    assert distance(small[3]) < distance(small[0]) * 0.8, [distance(m) for m in small.values()]
    assert tilted(aa=3, sharp=2).data != modes[3].data
    write(folder, scene=SCENE)

    # Fundo distante: preenche o horizonte e não toca no que está perto.
    (a / "ceu.hdr").write_bytes(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 8 +X 16\n" + bytes((90, 120, 200, 128)) * 128)
    high = 'sky={a="ceu"}, camera={x=0, y=300, z=30, focal=240, pitch=-0.12, shutter=0},'
    behind = [picture(folder, draws(3, "", high + more)) for more in ("", "far={at=900, height=300, land=0x4a7a30, ridge=0x707070},")]
    assert sum(abs(p - q) for p, q in zip(behind[0](160, 110), behind[1](160, 110))) > 20, "o fundo distante não apareceu"

    # Pintura: acabamento e desenho mudam a figura, e um nome errado é recusado.
    png(a / "lata.png", 32, 32, (150, 150, 150)), png(a / "lata_m.png", 32, 32, (255, 150, 0))
    (a / "lata_mapa.json").write_text(json.dumps({"lata": ["lata", *CARD["bloco"][1:]]}))
    paints = [picture(folder, draws(3, f'card("lata", "lata", 0, 0, 0, {{scale=3, base=0xc03020, stripe=0xffffff, coat={c}}})'))
              for c in ("{}", '{design="check"}', '{finish="rust"}')]
    assert len({bytes(p.data) for p in paints}) == 3
    write(folder, draw=draws(3, 'card("teste", "bloco", 0, 0, 0, {base=0xffffff, coat={finish="ouro"}})'))
    adam(folder, "--headless", "--frames", "1", "--shot", folder / "a.bmp", fail="coat.finish desconhecido: ouro")
    write(folder, draw=draws(3, body))

    # Ao abrir como na janela, todos os pipelines são montados antes do primeiro quadro.
    adam(folder, "--headless", "--live", "--frames", "2", "--shot", folder / "a.bmp")

    # O mesmo estado dá a mesma imagem.
    write(folder, draw=draws(3, body + ' puff(4, 5, 1, 2, 0xffffff, .5) streak(-9, 2, 0, -2, 8, 0, .3, 0xffc040, 1, 4, .3, 60, 6) vortex(6, 0, -4, 20, 2, 0xffffff)'))
    shots = [folder / "1.bmp", folder / "2.bmp"]
    for shot in shots:
        agent(folder, {"steps": 3, "shot": str(shot), "get": []})
    assert shots[0].read_bytes() == shots[1].read_bytes()

    # Erros que o autor do jogo comete
    write(folder, draw="function draw(s) puff(0, 0, 0, 1, 0xffffff) end")
    adam(folder, "--headless", "--frames", "1", "--shot", folder / "a.bmp", fail="dentro de stage")
    write(folder, draw='function draw(s) stage({}, function() card("nada", "x", 0, 0, 0) end) end')
    adam(folder, "--headless", "--frames", "1", "--shot", folder / "a.bmp", fail="nada_mapa.json")

with game({}, draw="function draw(s) stage({}, function() end) end") as folder:
    adam(folder, "--headless", "--frames", "1", "--shot", folder / "a.bmp", fail='"stage": true')
print("ok")
