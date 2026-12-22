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
  local function banner(title, hint)
    box(0, 150, 960, 130, c("light"), 0.94)
    box(0, 150, 14, 130, c("enemy"))
    say(48, 198, title, 44, c("ink"), "left", strong, 860)
    say(48, 250, hint, 20, c("ink"), "left", body, 860)
  end

  box(0, 0, 960, 540, c("background"))
  for x = 60, 900, 120 do
    for y = 60, 420, 120 do
      box(x - 6, y - 1, 13, 3, c("mark"))
      box(x - 1, y - 6, 3, 13, c("mark"))
    end
  end
  for _, f in ipairs(s.foes or {}) do
    round_box(f.x, f.y, f.w, f.h, 6, c("enemy"))
  end
  for _, b in ipairs(s.shots or {}) do
    circle(b.x+4, b.y+4, 4, c("shot"))
  end
  for _, p in ipairs(s.fx.particles or {}) do
    box(p.x, p.y, p.size, p.size, p.color, math.min(1, p.life/16))
  end
  local e = s.entities[1]
  if (s.safe or 0) % 10 < 6 then
    circle(e.x+14, e.y+14, 15, c("player"))
  end
  box(0, 500, 960, 40, c("bar"))
  say(20, 520, t.text.score .. " " .. s.score, 20, c("light"))
  say(480, 520, t.text.wave .. " " .. s.wave, 20, c("light"), "center")
  say(940, 520, t.text.lives .. " " .. s.lives, 20, c("light"), "right")
  if t.placeholder then say(20, 20, t.text.tag, 14, c("ink")) end
  if s.phase == "title" then banner(s.title, t.text.start)
  elseif s.phase == "paused" then banner(t.text.paused, t.text.resume)
  elseif s.phase == "over" then banner(t.text.over, t.text.again) end
end
