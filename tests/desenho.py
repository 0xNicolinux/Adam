"""draw.lua: cada comando medido em pixels, misturas de cor, texto e erros."""

import shutil

from support import FIXTURES, ROOT, adam, agent, game, picture, write

GRAY = "box(0,0,960,540,0x808080) "


def draws(code):
    return f"function draw(s) {code} end"


with game() as folder:
    shutil.copytree(FIXTURES / "imagens", folder / "assets", dirs_exist_ok=True)
    shutil.copy(ROOT / "src" / "fonts" / "NotoSans-Bold.ttf", folder / "assets" / "Jogo.ttf")

    # Formas
    p = picture(folder, draws("""
      box(0,0,960,540,0x102030)
      box(10,10,20,20,0xff0000)  circle(100,100,30,0x00ff00)  ring(200,100,30,0x0000ff,6)
      line(300,100,400,100,0xffff00,10)  polygon({500,50, 600,50, 600,150, 550,100, 500,150},0xff00ff)
      outline({650,50, 750,50, 750,150, 650,150},0x00ffff,8)  round_box(800,50,100,100,30,0xffffff)
      gradient(0,200,100,100,0xff0000,0x0000ff,90)  box(120,200,100,100,{from=0,to=0xffffff,angle=0})
      triangles({300,200,0xff8000, 400,200,0xff8000, 300,300,0xff8000})"""))
    assert (p.w, abs(p.h)) == (960, 540) and p(5, 5) == (16, 32, 48)
    assert p(20, 20) == (255, 0, 0) and p(100, 100) == (0, 255, 0)
    assert p(200, 100) == (16, 32, 48) and p(230, 100) == (0, 0, 255) and p(350, 100) == (255, 255, 0)
    assert p(510, 120) == (255, 0, 255) and p(550, 130) == (16, 32, 48), "polígono côncavo"
    assert p(700, 100) == (16, 32, 48) and p(700, 50) == (0, 255, 255)
    assert p(850, 100) == (255, 255, 255) and p(802, 52) == (16, 32, 48), "canto arredondado"
    p.near(50, 201, (253, 0, 2), 4), p.near(50, 298, (3, 0, 252), 4), p.near(170, 250, (128, 128, 128), 4)
    assert p(310, 210) == (255, 128, 0) and p(390, 290) == (16, 32, 48)

    # Misturas: o mesmo laranja a 50% sobre cinza, por todos os caminhos de desenho.
    shapes = """box(10,Y,40,40,0xff8000,.5) circle(80,Y+20,20,0xff8000,.5) line(110,Y+20,150,Y+20,0xff8000,40,.5)
      image("meio",160,Y,40,40) image("meio",210,Y,40,40,{angle=90}) round_box(260,Y,40,40,8,0xff8000,.5)
      triangles({310,Y,0xff8000,350,Y,0xff8000,350,Y+40,0xff8000,310,Y,0xff8000,350,Y+40,0xff8000,310,Y+40,0xff8000},.5)
      image("branco",360,Y,40,40,{tint=0xff8000,alpha=.5}) """
    for y, mode, color in [(10, "normal", (191, 128, 64)), (60, "add", (255, 192, 128)), (110, "multiply", (128, 96, 64))]:
        p = picture(folder, draws(GRAY + f'blend("{mode}") ' + shapes.replace("Y", str(y))))
        for x in (30, 80, 130, 180, 230, 280, 330, 380):
            p.near(x, y + 20, color)
    p = picture(folder, draws(GRAY + "round_box(300,300,100,60,20,0xffffff)"))
    assert all(v[0] >= 128 for v in p.colors(296, 296, 404, 364)), "a borda suavizada não pode escurecer"

    # Posição: transform, camera, clip e fundo guardado
    p = picture(folder, """
local vezes = 0
function draw(s)
  backdrop("ceu", function() vezes = vezes + 1 box(0,0,960,540,0x100000) end)
  assert(vezes == 1 and screen() == 960)
  transform(100,100,90,2,function()
    transform(10,0,0,1,function() triangles({0,0,0xff0000,20,0,0xff0000,0,20,0xff0000}) end)
    blend("add") box(0,-20,10,10,0x001000)
  end)
  box(10,10,10,10,0x0000ff)
  clip(300,300,50,50,function() box(280,280,100,40,0x00ff00) clip(0,0,320,540,function() box(300,320,50,30,0xffffff) end) end)
  camera({x=1000,y=1000,zoom=2},function() box(1000,1000,10,10,0xff00ff) end)
end""")
    assert p(92, 128) == (255, 0, 0) and p(130, 110) == (16, 16, 0) and p(15, 15) == (0, 0, 255), "mistura volta ao normal"
    assert p(310, 310) == (0, 255, 0) and p(290, 310) == (16, 0, 0) and p(355, 310) == (16, 0, 0)
    assert p(310, 330) == (255, 255, 255) and p(330, 330) == (16, 0, 0)
    assert p(490, 280) == (255, 0, 255) and p(505, 280) == (16, 0, 0)

    # Imagens: recorte, proporção, espelho, extensão opcional e filtro
    p = picture(folder, draws("""image("dupla",0,0,200,100) image("dupla.png",300,0,200,100,{flip=true})
      image("dupla",0,200,100,100,{src={1,0,1,1}}) image("dupla",300,200,100,100,{src={x=0,y=0,w=1,h=1},filter="nearest"})
      image("paisagem",500,200,nil,100)
      local w, h = image_size("dupla") assert(w == 2 and h == 1)"""))
    assert p(5, 50) == (255, 0, 255) and p(195, 50) == (0, 255, 0) and p(305, 50) == (0, 255, 0)
    assert p(50, 250) == (0, 255, 0) and p(350, 250) == (255, 0, 255) and p(505, 250) != (0, 0, 0)
    assert len(p.colors(0, 50, 200, 51)) > 2, "o filtro padrão mistura"

    # Pixel art: tela pequena, sem mistura entre pixels nem borda suavizada
    write(folder, scene={"screen": {"w": 320, "h": 180, "pixel": True}})
    p = picture(folder, draws('image("dupla",0,0,200,100) circle(260,60,30,0xffffff)'), scale=3)
    assert (p.w, abs(p.h)) == (960, 540)
    assert p.colors(0, 150, 600, 151) == {(255, 0, 255), (0, 255, 0)}
    assert p.colors(680, 80, 880, 280) == {(0, 0, 0), (255, 255, 255)}
    write(folder, scene={})

    # Texto
    p = picture(folder, draws("""
      local a, b = measure("coração", 20), measure("coração", 40) assert(b > a*1.8 and b < a*2.2)
      local _, one = measure("Maçã", {size=20}) local _, two = measure("Maçã\\nMaçã", {size=20}) assert(two > one*1.7)
      local w = measure("uma frase longa o bastante para quebrar", {size=20, width=150}) assert(w <= 150)
      text(480,100,"■■■",0xffffff,{size=40,align="right"})  text(480,200,"HHH",0xffffff,{size=40,font="Jogo"})
      transform(100,300,0,4,function() text(0,0,"H",0xffffff,20) end)
      for i, g in ipairs({"←","↑","→","↓"}) do text(i*80,440,g,0xffffff,44) end"""))
    assert p.colors(482, 100, 600, 150) == {(0, 0, 0)}, "align=right passou da âncora"
    assert (255, 255, 255) in p.colors(480, 200, 600, 250)
    row = [p(x, 350) for x in range(100, 160)]
    assert sum(0 < v[0] < 255 for v in row) <= 6, "texto ampliado por transform precisa sair nítido"
    arrows = {tuple(p(i * 80 + x, 440 + y) for x in range(0, 44, 3) for y in range(0, 60, 3)) for i in range(1, 5)}
    assert len(arrows) == 4

    # Erros citam o arquivo e a linha
    for code, message in [
        ("while true do end", "limite de instruções"), ("os.exit()", "os"), ("\nbox(0, 0)", "caso/draw.lua:2:"),
        ('image("nada",0,0)', "imagem não encontrada em assets/: nada"), ('image("../x.png",0,0)', "sem pasta"),
        ('text(0,0,"a",0,{font="nada.ttf"})', "fonte não encontrada"), ('text(0,0,"a",0,{align="meio"})', "left, center, right"),
        ('text(0,0,"a",0,2)', "pixels"), ("polygon({1,2,3},0)", "x1,y1"), ("triangles({1,2,3})", "9 números"),
        ('blend("nada")', "multiply"), ("transform(0,0,0,0,function() end)", "escala"), ("box(0/0,0,1,1,0)", "fora do limite"),
        ('backdrop("a",function() backdrop("b",function() end) end)', "backdrop"),
        ("transform(0,0,45,1,function() clip(0,0,1,1,function() end) end)", "giro"),
        ("transform(0,0,0,1,function() error('dentro') end)", "dentro"),
    ]:
        write(folder, draw=draws(code))
        adam(folder, "--headless", "--frames", 0, "--shot", folder / "x.png", fail=message)
    (folder / "draw.lua").unlink()
    adam(folder, "--headless", "--frames", 0, "--shot", folder / "x.png", fail="falta draw.lua")
    assert adam(folder, "--headless", "--frames", 1), "sem captura não precisa de draw.lua"

    # O agente mede, captura e continua depois de um erro de desenho
    write(folder, draw=draws("if s.frame == 2 then error('quadro dois') end box(0,0,9,9,0xffffff)"))
    shot = str(folder / "y.png")
    a, b, c = agent(folder, {"steps": 2, "shot": shot}, {"steps": 1, "shot": shot}, {"steps": 3, "profile": True}, code=1)
    assert "quadro dois" in a["error"] and b["frame"] == 3 and (folder / "y.png").read_bytes()[:4] == b"\x89PNG"
    assert c["profile"]["steps"] == 3 and c["profile"]["max_ms"] >= c["profile"]["p95_ms"] > 0
