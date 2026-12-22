-- Colete itens fugindo do perseguidor. X e Z no chão, Y para cima.
local function setup(s)
  s.phase, s.score, s.time, s.vy = "play", 0, 0, 0
  adam.find(s, "hero").position = {0, 0.5, 0}
  adam.find(s, "pickup").position = {4, 0.6, 0}
  adam.find(s, "chaser").position = {-6, 0.5, -4}
end

function step(s, input)
  local tap = adam.edges(s, input)
  if s.phase ~= "play" and s.phase ~= "paused" then
    if tap.start or tap.restart or tap.action then setup(s) end
    return s
  end
  if tap.restart then setup(s) return s end
  if tap.pause then s.phase = s.phase == "paused" and "play" or "paused" end
  if s.phase == "paused" then return s end
  s.time = s.time + 1

  local hero = adam.find(s, "hero").position
  local dx, dz = adam.normalize(
    (input.right and 1 or 0) - (input.left and 1 or 0),
    (input.down and 1 or 0) - (input.up and 1 or 0))
  local speed = input.boost and 7 or 5
  hero[1] = adam.clamp(hero[1] + dx*speed/60, -7.5, 7.5)
  hero[3] = adam.clamp(hero[3] + dz*speed/60, -5.5, 5.5)
  if tap.action and hero[2] <= 0.5 then s.vy, s.sound = 6.5, 520 end
  s.vy = s.vy - 18/60
  hero[2] = math.max(0.5, hero[2] + s.vy/60)
  if hero[2] == 0.5 then s.vy = 0 end

  local pickup = adam.find(s, "pickup").position
  if adam.distance3(hero, pickup) < 0.8 then
    s.score, s.sound = s.score + 1, 880
    if s.score >= s.goal then s.phase = "won" return s end
    pickup[1] = math.floor(adam.random(s)*13) - 6
    pickup[3] = math.floor(adam.random(s)*9) - 4
  end
  local chaser = adam.find(s, "chaser").position
  if s.time > 60 then
    adam.approach3(chaser, {hero[1], 0.5, hero[3]}, 1.8 + s.score*0.25)
  end
  if adam.distance3(hero, chaser) < 0.85 then s.phase, s.sound = "lost", -1 end
  return s
end
