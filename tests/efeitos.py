"""Luz, camadas, malha, paleta, profundidade e partículas, medidas em pixels."""

import random
import shutil
import struct
import zlib

from support import FIXTURES, Picture, adam, agent, game, picture, write


def draws(code):
    return f"function draw(s) {code} end"


with game() as folder:
    shutil.copytree(FIXTURES / "imagens", folder / "assets", dirs_exist_ok=True)

    # Camada: alfa do conjunto, desfoque, deslocamento e misturas
    p = picture(folder, draws("""box(0,0,960,540,0x808080)
      layer({alpha=.5}, function() box(10,10,40,40,0xff8000) box(30,10,40,40,0xff8000) end)
      layer({blur=8}, function() box(200,100,100,100,0xffffff) end)
      layer({x=100,y=50}, function() box(400,100,20,20,0xff0000) end)
      layer({blend="add"}, function() box(600,100,20,20,0x402000) layer({tint=0x00ff00}, function() box(640,100,20,20,0xffffff) end) end)
      layer({blend="multiply"}, function() box(700,100,20,20,0x800000) end)"""))
    p.near(20, 30, (191, 128, 64)), p.near(40, 30, (191, 128, 64))
    assert p(250, 150) == (255, 255, 255) and 150 < p(200, 150)[0] < 240, "o desfoque amacia a borda"
    assert p(150, 150) == (128, 128, 128) and p(410, 110) == (128, 128, 128) and p(510, 160) == (255, 0, 0)
    p.near(610, 110, (192, 160, 128)), p.near(650, 110, (128, 255, 128)), p.near(710, 110, (64, 0, 0))

    # Reflexo e onda
    p = picture(folder, draws("""layer({mirror=300}, function() box(100,200,50,50,0xff0000) box(100,250,50,50,0x0000ff) end)
      layer({wave={size=20,length=100}}, function() box(500,0,50,200,0x00ff00) end)"""))
    assert p(120, 325) == (0, 0, 255) and p(120, 375) == (255, 0, 0), "o mais perto da linha reflete primeiro"
    assert p(120, 225) == (0, 0, 0) and p(120, 410) == (0, 0, 0)
    assert p(565, 25) == (0, 255, 0) and p(505, 25) == (0, 0, 0) and p(485, 75) == (0, 255, 0)

    # Luz: ambiente fora, cor cheia no centro; o recorte e a câmera valem dentro
    p = picture(folder, draws("""box(0,0,960,540,0xffffff)
      camera({x=480,y=270}, function() light(0x204060, function() glow(300,300,100,0xffffff) end) end)"""))
    p.near(800, 100, (32, 64, 96)), p.near(300, 300, (255, 255, 255))
    assert 32 < p(350, 300)[0] < 255 and p(405, 300) == p(800, 100)
    p = picture(folder, draws("box(0,0,960,540,0xffffff) vignette(1)"))
    assert p(480, 270) == (255, 255, 255) and p(2, 2)[0] < 20 and p(2, 270)[0] > p(2, 2)[0]

    # Malha e paleta
    p = picture(folder, draws("""mesh("branco",{100,100, 200,100, 300,150, 100,200, 200,200, 300,250},3,{tint=0xff0000})
      mesh("dupla",{400,100,500,100,400,200,500,200},2,{filter="nearest",src={1,0,1,1}})
      image("dupla",600,100,100,100,{filter="nearest",palette={{0xff00ff,0x102030}}})
      image("dupla",720,100,100,100,{filter="nearest"})"""))
    assert p(150, 150) == (255, 0, 0) and p(290, 110) == (0, 0, 0) and p(290, 230) == (255, 0, 0)
    assert p(450, 150) == (0, 255, 0) and p(610, 150) == (16, 32, 48) and p(690, 150) == (0, 255, 0)
    assert p(730, 150) == (255, 0, 255), "a paleta não muda a imagem original"

    # Profundidade igual em camera() e em adam.project
    p = picture(folder, draws("""local cam = {x=1000,y=270}
      camera(cam, function() box(300,270,20,20,0xffffff) end, .5)
      local x, y = adam.project(cam, 300, 270, .5) assert(x == 280 and y == 405)
      local wx, wy = adam.unproject(cam, x, y, .5) assert(wx == 300 and wy == 270)"""))
    assert p(285, 410) == (255, 255, 255)

    # Tela pixel: a onda anda em pixels inteiros
    write(folder, scene={"screen": {"w": 320, "h": 180, "pixel": True}})
    p = picture(folder, draws("layer({wave={size=5,length=30}}, function() box(100,0,50,180,0xffffff) end)"), scale=3)
    assert p.colors(0, 0, 960, 540) == {(0, 0, 0), (255, 255, 255)}
    write(folder, scene={})

    # Partículas: giro, freio, cor e tamanho finais, e nada a mais no estado de quem não pediu
    write(folder, rules="""function step(s)
      if not s.fx then
        s.fx = {seed=1} s.simples = {seed=1}
        adam.burst(s.fx, 5, {x=100,y=100,width=40,speed=60,drag=3,spin=90,life=20,size=4,size_end=0,color=0xff0000,color_end=0x0000ff,fade=true})
        adam.burst(s.simples, 1, {x=300,y=300,speed=0,size=20,size_end=20,color=0,color_end=0xff00ff,life=20})
        adam.burst(s.simples, 1)
      end
      adam.particles(s.fx) adam.particles(s.simples)
      return s
    end""", draw=draws("adam.draw_particles(s.fx) adam.draw_particles(s.simples)"))
    shot = folder / "p.bmp"
    one, = agent(folder, {"steps": 10, "shot": str(shot)})
    s = one
    assert len(s["fx"]["particles"]) == 5 and "angle" in s["fx"]["particles"][0]
    assert not {"drag", "spin", "angle", "total"} & set(s["simples"]["particles"][1])
    Picture(shot).near(300, 300, (128, 0, 128), 14)

    # Imagem bem reduzida vira a média do desenho, igual em qualquer posição; o recorte de uma folha não puxa o vizinho.
    def png(name, w, h, at):
        def part(kind, data):
            return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
        rows = b"".join(b"\0" + b"".join(bytes(at(x, y)) for x in range(w)) for y in range(h))
        (folder / "assets" / name).write_bytes(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                                               + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b""))
    dice = random.Random(1)
    png("chuvisco.png", 256, 256, lambda x, y: (dice.choice((0, 255)),) * 3)
    png("folha.png", 256, 128, lambda x, y: (255, 0, 0) if x < 128 else (0, 0, 255))
    p = picture(folder, draws("""image("chuvisco",100.3,100.7,32,32) image("folha",300,100,16,16,{src={0,0,128,128}})
      image("folha",400,100,16,16,{src={128,0,128,128}}) image("chuvisco",500,100,32,32,{filter="nearest"})"""))
    soft = [v[0] for v in p.colors(103, 103, 130, 130)]
    assert min(soft) > 70 and max(soft) < 185, (min(soft), max(soft))
    assert p.colors(301, 101, 315, 115) == {(255, 0, 0)} and p.colors(401, 101, 415, 115) == {(0, 0, 255)}
    assert p.colors(501, 101, 531, 131) == {(0, 0, 0), (255, 255, 255)}, "nearest não mistura"

    # Girada, a beirada da imagem é suave; o miolo fica cheio.
    p = picture(folder, draws('image("branco",100,100,100,100,{angle=12,tint=0xffffff})'))
    edge = [p(x, y)[0] for x in range(80, 220) for y in range(80, 220)]
    assert p(150, 150) == (255, 255, 255) and sum(0 < v < 255 for v in edge) > 200

    # Um degradê fraco não mostra faixas (a mesma linha varia), e uma cor lisa sai exata.
    p = picture(folder, draws("gradient(0,0,960,270,0x101010,0x181818,0) box(0,270,960,270,0x7f4021)"))
    assert any(len({p(x, y) for y in range(50, 90)}) > 1 for x in range(100, 220)) and p.colors(0, 300, 960, 330) == {(127, 64, 33)}

    # O desfoque cresce sem saltos e conserva a luz.
    widths = []
    for radius in (3, 6, 6.5, 12, 13, 40):
        p = picture(folder, draws(f"layer({{blur={radius}}}, function() box(440,0,80,540,0xffffff) end)"))
        row = [p(x, 270)[0] / 255 for x in range(960)]
        assert abs(sum(row) - 80) < 1.5, (radius, sum(row))
        widths.append((sum(v * (x - 479.5) ** 2 for x, v in enumerate(row)) / sum(row) - 80 ** 2 / 12) ** .5)
    assert all(a < b for a, b in zip(widths, widths[1:])) and all(abs(w / r - .55) < .06 for w, r in zip(widths, (3, 6, 6.5, 12, 13, 40))), widths

    for code, message in [("layer({blend='x'},function() end)", "multiply"), ("layer({})", "function"),
                          ("mesh('branco',{0,0,1,1,2,2},2)", "grade"), ("image('branco',0,0,1,1,{palette={1}})", "palette"),
                          ("layer({},function() backdrop('a',function() end) end)", "backdrop"),
                          ("layer({},function() error('dentro') end)", "dentro")]:
        write(folder, draw=draws(code))
        adam(folder, "--headless", "--frames", 0, "--shot", folder / "x.png", fail=message)
