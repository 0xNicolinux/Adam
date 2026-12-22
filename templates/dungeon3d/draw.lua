-- Apresentação provisória, só para testar a mecânica. Substitua conforme brief.json:
-- cores, textos e fontes ficam em scene.json (theme); formas, HUD e telas, neste
-- arquivo. theme.font e theme.titleFont aceitam um .ttf/.otf de assets/.
function draw(s)
  local t = s.theme
  local m = t.models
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
  local function banner(title, hint)
    gfx.rect(0, 0, 960, 118, c("banner"))
    say(480, 46, title, 40, c("light"), "center", strong, 900)
    say(480, 90, hint, 20, c("light"), "center", body, 900)
  end

  local hero, chaser = s.entities[1].position, s.entities[2].position
  local mx, mz = 6, 4
  local cx, cz = mx + (hero[1]-mx)*0.15, mz + (hero[3]-mz)*0.15
  gfx.gradient(c("sky"), c("horizon"))
  gfx.camera(cx, 12.5, cz + 5.2, cx, 0, cz + 0.3, 46, true)
  gfx.light{direction={-0.35, 1, 0.3}, ambient=0.6, intensity=0.55, shadows=true, shadow_area=18, shadow_center={mx, 0, mz}}
  for row, line in ipairs(s.map) do
    for col = 1, #line do
      local x, z, ch = col-1, row-1, line:sub(col, col)
      if ch == "#" then gfx.model(m.wall, x, 0, z, 1, 0, c("tint"))
      else
        gfx.model(m.floor, x, 0, z, 1, 0, c("tint"))
        if ch == "b" then gfx.model(m.obstacle, x, 0, z, 1.4) end
      end
    end
  end
  local exit = s.chest
  if not exit then
    for _, found in ipairs(adam.marks(s.map, 1, "C")) do exit = {found.col-1, found.row-1} end
  end
  gfx.model(m.exit, exit[1], 0.06, exit[2], 1.4)
  for j, i in ipairs(s.loot or {}) do
    gfx.model(m.pickup, i[1], 0.12 + 0.06*math.sin(s.frame*0.1 + j), i[2], 1.2, s.frame*3 + j*40)
  end
  local bob = 0.02 * math.abs(math.sin(s.frame * 0.25))
  gfx.model(m.hero, hero[1], bob, hero[3], 1, s.face or 0)
  gfx.model(m.chaser, chaser[1], bob, chaser[3], 1.05, s.chaserFace or 0)
  gfx.overlay()
  local status = string.format("%s %d/%d", t.text.score, s.coins, s.total or 3)
  if s.total and s.coins == s.total then status = status .. "  ·  " .. t.text.open end
  say(24, 516, status, 22, c("ink"), "left", strong, 700)
  if t.placeholder then say(936, 518, t.text.tag, 14, c("ink"), "right") end
  if s.phase == "title" then banner(s.title, t.text.start)
  elseif s.phase == "paused" then banner(t.text.paused, t.text.resume)
  elseif s.phase == "won" then banner(t.text.won, t.text.again)
  elseif s.phase == "lost" then banner(t.text.lost, t.text.again) end
end
