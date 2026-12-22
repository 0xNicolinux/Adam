-- Apresentação provisória, só para testar a mecânica. Substitua conforme brief.json:
-- cores, textos e fontes ficam em scene.json (theme); formas, HUD e telas, neste
-- arquivo. theme.font e theme.titleFont aceitam um .ttf/.otf de assets/.
function draw(s)
  local t = s.theme
  local function c(name) return tonumber(t.colors[name], 16) end
  local body, strong = t.font or "sans", t.titleFont or "bold"
  -- Texto centrado em y; com max, encolhe até caber na caixa.
  local function say(x, y, str, size, color, align, face, max)
    face = face or body
    while max and size > 10 and gfx.measure(str, {size=size, font=face}) > max do
      size = size - 1
    end
    gfx.text(x, y, str, color, {size=size, font=face, align=align, valign="middle"})
  end
  local function side(title, hint, extra)
    gfx.round_box(-20, -20, 440, 580, 20, c("panel"), 0.94)
    say(32, 196, title, 46, c("ink"), "left", strong, 356)
    gfx.text(32, 244, hint, c("ink"), {size=20, font=body, width=356})
    if extra then say(32, 340, extra, 22, c("ink"), "left", strong, 356) end
  end

  local hero, pickup, chaser = s.entities[1].position, s.entities[2].position, s.entities[3].position
  gfx.gradient(c("sky"), c("horizon"))
  gfx.camera(hero[1]*0.4, 10, hero[3]*0.4 + 11, hero[1]*0.4, 0, hero[3]*0.4, 48, true)
  -- luz com sombra projetada: ajuda a ler a altura do salto
  gfx.light{direction={-0.4, 1, 0.35}, ambient=0.55, intensity=0.6, shadows=true, shadow_area=26, shadow_center={0, 0, 0}}
  for x = -8, 8 do
    for z = -6, 6 do
      gfx.box(x, -0.2, z, 0.96, 0.4, 0.96, c((x+z) % 2 == 0 and "floor" or "floorAlt"))
    end
  end
  for x = -8, 8, 4 do
    gfx.box(x, 0.5, -7, 0.8, 1.4, 0.8, c("prop"))
  end
  local bob = 0.15 * math.sin(s.frame * 0.1)
  gfx.cylinder(pickup[1], pickup[2] + bob, pickup[3], 0.35, 0.6, c("pickup"), 8)
  gfx.ball(hero[1], hero[2], hero[3], 0.5, 0.5, 0.5, c("player"), 24)
  gfx.ball(hero[1]-0.16, hero[2]+0.14, hero[3]+0.44, 0.09, 0.12, 0.08, c("eyes"))
  gfx.ball(hero[1]+0.16, hero[2]+0.14, hero[3]+0.44, 0.09, 0.12, 0.08, c("eyes"))
  gfx.box(chaser[1], chaser[2], chaser[3], 0.75, 0.75, 0.75, c("enemy"), s.frame * 3)
  gfx.overlay()
  say(936, 30, string.format("%s %d/%d", t.text.score, s.score, s.goal), 24, c("ink"), "right", strong)
  if t.placeholder then say(936, 522, t.text.tag, 14, c("ink"), "right") end
  if s.phase == "title" then side(s.title, t.text.help, t.text.start)
  elseif s.phase == "paused" then side(t.text.paused, t.text.resume)
  elseif s.phase == "won" then side(t.text.won, t.text.again)
  elseif s.phase == "lost" then side(t.text.lost, t.text.again) end
end
