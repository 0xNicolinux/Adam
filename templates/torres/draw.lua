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
    while max and size > 10 and measure(str, {size=size, font=face}) > max do
      size = size - 1
    end
    text(x, y, str, color, {size=size, font=face, align=align, valign="middle"})
  end
  box(0, 0, 960, 540, c("background"))
  if s.phase == "title" or not s.ready then
    say(480, 196, s.title, 60, c("ink"), "center", strong, 880)
    for _, b in ipairs(s.buttons or {}) do
      round_box(b.x, b.y, b.w, b.h, 12, c("cursor"))
      say(b.x + b.w/2, b.y + b.h/2, t.text.start, 22, c("panel"), "center", strong, b.w - 20)
    end
  else
    for y = 1, 8 do
      for x = 0, 15 do
        local road = s.road[x .. "," .. y]
        box(x*60 + (road and 0 or 1), y*60 + (road and 0 or 1), road and 60 or 58, road and 60 or 58, c(road and "road" or "grid"))
      end
    end
    for _, e in ipairs(s.entities) do
      if e.tower then
        round_box(e.x+10, e.y+10, 40, 40, 8, c(e.tower))
        if e.tower == "heavy" then circle(e.x+30, e.y+30, 9, c("panel")) end
      elseif e.enemy then
        circle(e.x+30, e.y+30, e.enemy == "brute" and 22 or 15, c(e.enemy))
        box(e.x+10, e.y+2, 40, 5, c("panel"))
        box(e.x+10, e.y+2, 40 * adam.clamp(e.hp / s.kinds[e.enemy].hp, 0, 1), 5, c("base"))
      else
        round_box(e.x+6, e.y+6, 48, 48, 10, c("base"))
      end
    end
    for _, shot in ipairs(s.shots) do
      line(shot.x, shot.y, shot.u, shot.v, c("shot"), 4)
    end
    local x, y = s.cursor.x*60, s.cursor.y*60
    local spec = s.types[s.order[s.kind]]
    ring(x + 30, y + 30, spec.range, c("cursor"), 2, 0.5)
    round_frame(x, y, 60, 60, 8, c("cursor"), 4)
    box(0, 0, 960, 58, c("panel"))
    say(16, 18, string.format("%s %d    %s %d    %s %d/%d", t.text.coins, s.coins, t.text.lives, s.lives, t.text.wave, s.waves.wave or 1, #s.waveList), 19, c("ink"))
    say(16, 43, string.format("%s  %d", spec.name, spec.cost), 16, c(s.order[s.kind]), "left", strong, 190)
    if s.persist and s.persist.vidas then
      say(944, 18, t.text.best .. " " .. s.persist.vidas, 17, c("soft"), "right")
    end
    say(220, 43, t.text.help, 14, c("soft"), "left", body, 720)
    if s.phase == "won" or s.phase == "lost" then
      round_box(230, 190, 500, 150, 16, c("panel"), 0.96)
      say(480, 238, s.phase == "won" and t.text.won or t.text.lost, 42, c(s.phase == "won" and "base" or "walker"), "center", strong, 460)
      say(480, 300, t.text.again, 20, c("ink"), "center", body, 460)
    end
  end
  if t.placeholder then say(944, 527, t.text.tag, 14, c("soft"), "right") end
end
