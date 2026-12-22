-- Apresentação provisória, só para testar a mecânica. Substitua conforme brief.json:
-- cores, textos e fontes ficam em scene.json (theme); formas, retratos e telas, neste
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
  if s.phase == "title" then
    say(480, 188, s.title, 60, c("ink"), "center", strong, 880)
    local seen = 0
    for _ in pairs(s.persist or {}) do seen = seen + 1 end
    if seen > 0 then say(480, 252, t.text.endings .. ": " .. seen, 20, c("soft"), "center") end
  elseif s.view then
    round_box(120, 118, 120, 142, 28, c("figure"))
    circle(180, 82, 34, c("figure"))
    round_box(270, 60, 570, 200, 16, c("edge"))
    round_box(272, 62, 566, 196, 14, c("panel"))
    say(296, 86, s.view.who or "", 17, c("soft"), "left", strong, 520)
    -- a fala quebra na largura do painel e encolhe se ficar alta demais
    local style = {size=23, font=body, width=520}
    while style.size > 12 and select(2, measure(s.view.text, style)) > 140 do
      style.size = style.size - 1
    end
    text(296, 106, s.view.text, c("ink"), style)
    if s.phase == "end" then say(480, 320, t.text["end"], 30, c("ink"), "center", strong, 880) end
  end
  for _, b in ipairs(s.buttons or {}) do
    local on = s.menu and s.menu.focus == b.id
    round_box(b.x, b.y, b.w, b.h, 10, c(on and "focus" or "edge"))
    if not on then round_box(b.x+2, b.y+2, b.w-4, b.h-4, 8, c("panel")) end
    say(b.x + b.w/2, b.y + b.h/2, b.label, 19, c(on and "focusInk" or "ink"), "center", body, b.w - 24)
  end
  say(20, 526, t.text.help, 14, c("soft"), "left", body, 760)
  if t.placeholder then say(944, 526, t.text.tag, 14, c("soft"), "right") end
end
