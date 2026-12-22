-- Vitrine dos recursos de desenho 2D: texto, imagens e formas.
function draw(s)
  box(0, 0, 960, 540, 0xf5efe0)
  -- sondas de cor lidas pelo teste
  box(0, 0, 20, 20, 0x102030)
  gradient(940, 0, 20, 100, 0xff0000, 0x0000ff)
  round_box(30, 30, 420, 230, 24, 0xfffaf0)
  round_frame(30, 30, 420, 230, 24, 0x8a6b45, 3)
  text(240, 46, "Ação, coração e pão de queijo", 0x2b2118, {size=28, align="center"})
  text(240, 92, "ÀÉÍÓÚ âêô ãõ ç — “aspas” …", 0x2f6f73, {size=24, font="bold", align="center"})
  text(240, 134, "Texto longo quebra na largura pedida e pode ser centralizado sem contas no jogo.",
    0x2b2118, {size=18, width=384, align="center"})
  text(48, 200, "fonte antiga: não mudou", 0x8a3b2b, 2)
  local label = "medido"
  local w, h = measure(label, {size=22})
  round_box(48, 224, w + 16, h + 4, 6, {from=0xf4c36a, to=0xe08a4a})
  text(56, 226, label, 0x2b2118, {size=22})
  text(430, 226, "à direita", 0x2b2118, {size=22, align="right"})
  text(250, 238, "do jogo", 0x2b2118, {size=22, font="Jogo.ttf", valign="middle"})

  image("paisagem", 480, 30, 320, 200)
  image("selo", 820, 40, 110)
  image("selo.png", 820, 160, 80, 80, {angle=20, alpha=0.6, tint=0x88aaff})
  image("selo", 902, 168, 48, 48, {filter="nearest", src={16, 16, 32, 32}, flip=true})
  sprite("selo", 850, 250, 64, 64)

  polygon({60,320, 200,290, 170,360, 240,440, 90,430, 130,370}, {from=0x2f6f73, to=0x7fb8a4, angle=0})
  outline({60,320, 200,290, 170,360, 240,440, 90,430, 130,370}, 0x1f3f46, 4)
  circle(340, 370, 60, 0xc0392b)
  ring(340, 370, 80, 0x2b2118, 3)
  line(440, 300, 560, 440, 0x2b2118, 1)
  line(460, 300, 580, 440, 0x2b2118, 5)
  outline({600,440, 650,300, 700,400, 750,310}, 0x8a3b2b, 8, 1, true)
  tri(780,440, 830,330, 880,440, 0x3f7d4e)
  gradient(40, 480, 880, 30, 0x2b2118, 0xf4c36a, 0)
end
