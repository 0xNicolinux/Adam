-- Sobreviva às ondas. Mira no ponteiro; sem clique, atira no inimigo mais perto.
local function setup(s)
  s.phase, s.score, s.lives, s.wave, s.cool = "play", 0, 3, 0, 0
  s.shots, s.foes, s.safe, s.next = {}, {}, 0, 1
  s.fx = {seed=3}
  local player = adam.find(s, "player")
  player.x, player.y = 466, 256
end

local function wave(s)
  s.wave = s.wave + 1
  for _ = 1, 3 + s.wave * 2 do
    local side = math.floor(adam.random(s) * 4)
    local along = adam.random(s)
    local x = side == 0 and -30 or side == 1 and 990 or along * 960
    local y = side == 2 and -30 or side == 3 and 570 or along * 540
    s.foes[#s.foes+1] = {x=x, y=y, w=26, h=26, speed=55 + s.wave*8 + adam.random(s)*30}
  end
end

local function nearest(s, x, y)
  local best, found = 1e18, nil
  for _, f in ipairs(s.foes) do
    local d = (f.x+13-x)^2 + (f.y+13-y)^2
    if d < best then best, found = d, f end
  end
  return found
end

function step(s, input)
  local tap = adam.edges(s, input)
  if s.phase == "title" or s.phase == "over" then
    if tap.start or tap.restart or tap.action then setup(s) end
    return s
  end
  if tap.restart then setup(s) return s end
  if tap.pause then s.phase = s.phase == "paused" and "play" or "paused" end
  if s.phase == "paused" then return s end

  local player = adam.find(s, "player")
  local mx, my = adam.normalize(
    (input.right and 1 or 0) - (input.left and 1 or 0),
    (input.down and 1 or 0) - (input.up and 1 or 0))
  local speed = input.boost and 330 or 250
  player.x = adam.clamp(player.x + mx*speed/60, 0, 960 - player.w)
  player.y = adam.clamp(player.y + my*speed/60, 0, 540 - player.h)
  local cx, cy = player.x + 14, player.y + 14

  s.cool = math.max(0, s.cool - 1)
  s.safe = math.max(0, s.safe - 1)
  if #s.foes == 0 then wave(s) end
  if s.cool == 0 and (input.click or input.action) then
    local tx, ty
    if input.click then tx, ty = input.pointerX, input.pointerY
    else
      local f = nearest(s, cx, cy)
      if f then tx, ty = f.x+13, f.y+13 end
    end
    if tx then
      local dx, dy, d = adam.normalize(tx-cx, ty-cy)
      if d > 0 then
        s.shots[#s.shots+1] = {x=cx-4, y=cy-4, w=8, h=8, vx=dx*620, vy=dy*620}
        s.cool = 10
        adam.tone(s, 660, {duration=0.06})
      end
    end
  end

  for j = #s.shots, 1, -1 do
    local b = s.shots[j]
    b.x, b.y = b.x + b.vx/60, b.y + b.vy/60
    local gone = b.x < -20 or b.x > 980 or b.y < -20 or b.y > 560
    for k = #s.foes, 1, -1 do
      if not gone and adam.overlap(b, s.foes[k]) then
        local f = table.remove(s.foes, k)
        adam.burst(s.fx, 14, {x=f.x+13, y=f.y+13, speed=160, life=24, size=3, color=tonumber(s.theme.colors.particle, 16), variation=1})
        s.score, gone = s.score + 10, true
        adam.tone(s, 220)
      end
    end
    if gone then table.remove(s.shots, j) end
  end
  for j = #s.foes, 1, -1 do
    local f = s.foes[j]
    local dx, dy = adam.normalize(cx-13-f.x, cy-13-f.y)
    f.x, f.y = f.x + dx*f.speed/60, f.y + dy*f.speed/60
    if s.safe == 0 and adam.overlap(f, player) then
      table.remove(s.foes, j)
      s.lives, s.safe = s.lives - 1, 90
      adam.tone(s, 1, {wave="noise", duration=0.25, release=0.2, volume=0.4})
      if s.lives == 0 then s.phase = "over" end
    end
  end
  adam.particles(s.fx)
  return s
end
