-- Vitrine do 3D: luz, sombras, texturas, billboards e HUD com imagem e texto.
function draw(s)
  gfx.gradient(0x9cc4e4, 0xe8e0cc)
  gfx.camera(7, 6, 10, 0, 1, 0, 45, true)
  gfx.light{direction={-0.5, 1, 0.35}, color=0xfff0d0, intensity=0.8,
    ambient=0.45, ambient_color=0xcfe0ff, shadows=s.shadows, shadow_area=22}
  gfx.plane(0, 0, 0, 30, 30, 0xffffff, {texture="piso.jpg", tile=3})
  gfx.box(-3, 1, 0, 2, 2, 2, 0xd98a5f, 25)
  gfx.box(0, 0.75, -3, 1.5, 1.5, 1.5, 0xffffff, {texture="piso.jpg", angle=45})
  gfx.ball(0.2, 1.2, 0.5, 1.2, 1.2, 1.2, 0x4f8f9d, 32)
  gfx.cylinder(3.5, 1.2, -0.5, 0.8, 2.4, 0xc9b458, 24)
  gfx.model("pyramid", 2, 0, 3, 1.2, 20)
  gfx.billboard("arvore.png", -5, 0, -3, 2.5, 5, {lit=true})
  gfx.billboard("arvore.png", 6, 0, -2, 2, 4)
  gfx.billboard("arvore.png", -5.5, 0, 3, 1.5, 3)
  gfx.billboard("selo", -2, 3.6, 0, 1, 1, {anchor="center"})

  gfx.overlay()
  gfx.round_box(16, 16, 380, 92, 14, 0xfffaf0, 0.92)
  gfx.round_frame(16, 16, 380, 92, 14, 0x8a6b45, 2)
  gfx.image("selo", 28, 30, 64)
  gfx.text(106, 26, "Praça da Estação", 0x2b2118, {size=30, font="bold"})
  gfx.text(106, 66, "Coração, maçã e avião às três", 0x2f6f73, {size=18})
  gfx.text(24, 510, "texto antigo: ação!", 0x2b2118, 2)
  gfx.polygon({880,30, 930,110, 830,110}, {from=0xc0392b, to=0xf4c36a})
  gfx.ring(880, 80, 56, 0x2b2118, 3)
  gfx.gradient(700, 500, 240, 24, 0x2b2118, 0xf4c36a, 0)
end
