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
  local function card(title, hint)
    round_box(176, 180, 608, 164, 18, c("edge"))
    round_box(179, 183, 602, 158, 15, c("panel"))
    say(480, 234, title, 44, c("ink"), "center", strong, 560)
    say(480, 300, hint, 20, c("ink"), "center", body, 560)
  end

  box(0, 0, 960, 540, c("background"))
  local cam = s.cam or {x=480, y=270}
  local function at(x, y) return adam.project(cam, x, y) end
  for j = 0, 9 do
    local x = (j * 220 - cam.x * 0.3) % 1200 - 160
    round_box(x, 250 + j % 3 * 40, 130, 320, 24, c("far"))
  end
  for _, w in ipairs(s.walls or {}) do
    local x, y = at(w.x, w.y)
    box(x, y, w.w, w.h, c("solid"))
    local row, col = w.y // s.tile + 1, w.x // s.tile + 1
    if row > 1 and s.map[row-1]:sub(col, col) ~= "#" then
      box(x, y, w.w, 4, c("edge"))
    end
  end
  for _, i in ipairs(s.loot or {}) do
    local x, y = at(i.x + 20, i.y + 20 + 3 * math.sin(s.frame * 0.1 + i.col))
    circle(x, y, 10, c("pickup"))
  end
  for _, k in ipairs(s.spikes or {}) do
    local x, y = at(k.x, k.y)
    for n = 0, 1 do
      polygon({x + n*20, y + 40, x + n*20 + 10, y + 18, x + n*20 + 20, y + 40}, c("hazard"))
    end
  end
  if s.flag then
    local x, y = at(s.flag.x, s.flag.y)
    round_box(x + 4, y - 20, 32, 60, 8, c("goal"))
    box(x + 10, y - 14, 20, 54, c("background"))
  end
  local hero = s.entities[1]
  local x, y = at(hero.x, hero.y)
  round_box(x, y, hero.w, hero.h, 8, c("player"))
  say(20, 24, string.format("%s %d/%d", t.text.pickups, s.coins, s.total or 3), 20, c("ink"))
  say(20, 50, t.text.falls .. " " .. s.deaths, 20, c("ink"))
  if t.placeholder then say(20, 524, t.text.tag, 14, c("panel")) end
  if s.phase == "title" then card(s.title, t.text.start)
  elseif s.phase == "paused" then card(t.text.paused, t.text.resume)
  elseif s.phase == "won" then card(t.text.won, t.text.again) end
end
