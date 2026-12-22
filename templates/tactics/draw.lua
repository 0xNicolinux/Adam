-- Apresentação provisória, só para testar a mecânica. Substitua conforme brief.json:
-- cores, textos e fontes ficam em scene.json (theme); formas, HUD e telas, neste
-- arquivo. theme.font e theme.titleFont aceitam um .ttf/.otf de assets/.
local function spot(cell) return 160 + (cell.col-1)*64 + 32, 60 + (cell.row-1)*64 + 32 end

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
  local map = s.levels[s.level]
  for row, ln in ipairs(map) do
    for col = 1, #ln do
      local x, y = 160 + (col-1)*64, 60 + (row-1)*64
      if ln:sub(col, col) == "#" then round_box(x+2, y+2, 60, 60, 8, c("wall"))
      else box(x, y, 64, 64, c((col+row) % 2 == 0 and "floor" or "floorAlt")) end
    end
  end
  if s.hero then
    local x, y = spot(s.door)
    round_box(x-24, y-28, 48, 56, 10, c(s.has and "doorOpen" or "door"))
    if not s.has then
      x, y = spot(s.key)
      polygon({x-14, y, x, y-14, x+14, y, x, y+14}, c("key"))
    end
    x, y = spot(s.guard)
    polygon({x-22, y+22, x, y-24, x+22, y+22}, c("enemy"))
    x, y = spot(s.hero)
    circle(x, y, 22, c("player"))
    say(160, 32, string.format("%s %d  ·  %s %d", t.text.level, s.level, t.text.turn, s.turn), 20, c("ink"))
    local goal = s.has and t.text.needDoor or t.text.needKey
    say(800, 32, goal, 20, c("ink"), "right", strong, 340)
  end
  say(160, 526, t.text.help, 14, c("ink"), "left", body, 640)
  if t.placeholder then say(944, 526, t.text.tag, 14, c("ink"), "right") end
  if s.phase == "caught" or s.phase == "won" then
    local title = s.phase == "won" and t.text.won or t.text.lost
    round_box(160, 60, 640, 448, 18, c("background"), 0.92)
    say(480, 262, title, 52, c(s.phase == "won" and "doorOpen" or "enemy"), "center", strong, 600)
    say(480, 322, t.text.again, 20, c("ink"), "center", body, 600)
  end
end
