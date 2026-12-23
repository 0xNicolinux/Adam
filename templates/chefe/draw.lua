-- Apresentação provisória, só para testar a luta. Troque conforme brief.json.
function draw(s)
  local t = s.theme
  local function c(name) return tonumber(t.colors[name], 16) end
  local function say(x, y, str, size, color, align)
    text(x, y, str, color, {size=size, font="bold", align=align, valign="middle"})
  end
  box(0, 0, 960, 540, c("background"))
  local dx, dy = adam.shake(s)
  local hero, boss = s.entities[1], s.entities[2]
  transform(dx, dy, 0, 1, function()
    for n = 0, 6 do round_box(40 + n*140, 120 + n % 2 * 60, 70, 400, 20, c("far")) end
    for _, w in ipairs(s.walls or adam.solids(s.map, s.tile)) do
      if w.oneway then round_box(w.x, w.y, w.w, 12, 5, c("edge"))
      else box(w.x - 20, w.y, w.w + 40, w.h, c("solid")) end
    end
    box(20, 440, 920, 4, c("edge"))

    -- Chefe: estica no aviso, achata na recuperação.
    local a = boss.act or {}
    local grow = a.stage == "warn" and 10 * a.t / a.length or a.stage == "rest" and -12 * (1 - a.t / a.length) or 0
    local color = (boss.flash or 0) > 0 and 0xffffff or a.stage == "warn" and a.t % 8 < 4 and c("warn") or c("boss")
    if a.stage ~= "dead" then
      round_box(boss.x + grow/2, boss.y - grow, boss.w - grow, boss.h + grow, 14, color)
      local eye = boss.x + boss.w/2 + (boss.face or -1) * 22
      circle(eye, boss.y + 34 - grow, a.phase == 2 and 10 or 7, c("panel"))
      circle(eye + (boss.face or -1) * 2, boss.y + 34 - grow, 3, c("ink"))
    end

    local m = hero.move or {face=1}
    local seen = (hero.safe or 0) % 8 < 5
    if seen then
      if m.state == "dash" then
        for n = 1, 2 do
          adam.sprite(hero, {x=hero.x - m.dx*22*n, y=hero.y - m.dy*22*n, filter="nearest", alpha=0.45/n, flash=0.7, flash_color=c("player")})
        end
      end
      adam.sprite(hero, {filter="nearest", flash=(hero.flash or 0) > 0 and 1 or 0})
    end
    local k = s.slash
    if k and k.t > 2 and k.t < 13 then
      local x, y, p = hero.x + hero.w/2, hero.y + 16, {}
      for n = 0, 10 do
        local r = math.rad(-80 + n*16)
        p[#p + 1], p[#p + 2] = x + k.face * 70 * math.cos(r), y + 40 * math.sin(r)
      end
      for n = 10, 0, -1 do
        local r = math.rad(-80 + n*16)
        p[#p + 1], p[#p + 2] = x + k.face * (30 + k.t*2) * math.cos(r), y + 36 * math.sin(r)
      end
      polygon(p, c("slash"), 1 - k.t / 14)
    end
    for _, p in ipairs(s.shots or {}) do
      circle(p.x, p.y, p.r + 3, c("ink"))
      circle(p.x, p.y, p.r, c("shot"))
    end
    for _, p in ipairs(s.fx and s.fx.particles or {}) do box(p.x, p.y, p.size, p.size, p.color, p.life / 18) end
  end)

  if s.phase ~= "title" then
    for n = 1, hero.max or 5 do round_box(20 + n*26 - 26, 20, 20, 20, 5, n <= hero.hp and c("player") or c("far")) end
    say(480, 492, t.text.boss, 18, c("panel"), "center")
    round_box(280, 508, 400, 12, 6, c("edge"))
    if boss.hp > 0 then round_box(282, 510, 396 * boss.hp / boss.max, 8, 4, c("warn")) end
  end
  if t.placeholder then say(940, 526, t.text.tag, 13, c("panel"), "right") end
  local title = ({title=s.title, won=t.text.won, lost=t.text.lost})[s.phase]
  if title and (s.ended or 60) > 30 then
    round_box(130, 170, 700, 150, 18, c("panel"))
    say(480, 225, title, 44, c("ink"), "center")
    say(480, 285, s.phase == "title" and t.text.start or t.text.again, 17, c("ink"), "center")
  end
end
