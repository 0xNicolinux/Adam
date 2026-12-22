-- Usa todos os comandos 2D.
function draw(s)
  local hero = s.entities[1]
  box(0, 0, 960, 540, 0x102030)
  sprite("dot", hero.x, hero.y, 40, 40)
  sprite("dot", 300, 100, 40, 40, 0xffffff, 0, 0, 2, 4, 0, true, 255)
  circle(500, 300, 30, 0xff0000)
  line(0, 500, 960, 500, 0x00ff00, 4)
  tri(700, 100, 760, 100, 730, 160, 0x0000ff)
  text(20, 20, "FRAME " .. s.frame, 0xffffff, 2)
end
