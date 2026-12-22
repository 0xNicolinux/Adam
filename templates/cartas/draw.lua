-- Apresentação provisória, só para testar a mecânica. Substitua conforme brief.json:
-- cores, textos e fontes ficam em scene.json (theme); formas, cartas e telas, neste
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
  local function frame(r, color, fill)
    round_box(r.x-4, r.y-4, r.w+8, r.h+8, 14, color)
    round_box(r.x, r.y, r.w, r.h, 10, fill)
  end
  box(0, 0, 960, 540, c("background"))
  if s.phase == "title" or not s.hand then
    say(480, 174, s.title, 60, c("ink"), "center", strong, 880)
    say(480, 248, t.text.rule, 22, c("soft"), "center", body, 880)
    for _, b in ipairs(s.buttons or {}) do
      frame(b, c("focus"), c("card"))
      say(b.x + b.w/2, b.y + b.h/2, t.text.start, 22, c("ink"), "center", strong, b.w - 20)
    end
  else
    round_box(80, 80, 800, 400, 24, c("table"))
    local focus = s.menu.focus
    for i, z in ipairs(s.zones) do
      frame(z, c(focus == z.id and "focus" or "edge"), c("table"))
      local pile = s.piles[i]
      say(z.x + 65, z.y + 22, pile and t.text.pile or t.text.trash, 15, c("soft"), "center", body, 118)
      say(z.x + 65, z.y + 88, tostring(pile and pile.sum or s.left), 50, c("ink"), "center", strong)
    end
    for i, r in ipairs(s.slots) do
      local card = s.hand[i]
      local x, y = r.x, r.y
      if s.drag.id == r.id then x, y = s.drag.x, s.drag.y end
      local edge = s.picked == r.id and "picked" or (focus == r.id and "focus" or "edge")
      frame({x=x, y=y, w=r.w, h=r.h}, c(edge), c("card"))
      say(x + 50, y + 65, tostring(card.n), 58, c("ink"), "center", strong)
    end
    say(165, 395, t.text.deck .. " " .. #s.deck, 20, c("soft"), "center", body, 140)
    say(80, 42, string.format("%s %d/%d    %s %d", t.text.closed, s.closed, s.goal, t.text.trashes, s.left), 22, c("ink"), "left", body, 560)
    if s.persist and s.persist.melhor then
      say(880, 42, t.text.best .. " " .. s.persist.melhor, 20, c("soft"), "right")
    end
    if s.phase == "won" or s.phase == "lost" then
      round_box(230, 190, 500, 150, 16, c("card"), 0.96)
      say(480, 238, s.phase == "won" and t.text.won or t.text.lost, 42, c(s.phase == "won" and "good" or "bad"), "center", strong, 460)
      say(480, 300, t.text.again, 20, c("ink"), "center", body, 460)
    end
  end
  say(20, 524, t.text.help, 14, c("soft"), "left", body, 800)
  if t.placeholder then say(944, 524, t.text.tag, 14, c("soft"), "right") end
end
