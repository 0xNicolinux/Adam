function step(s, i)
  local p = adam.find(s, "hero").position
  local gem = adam.find(s, "gem").position
  local dx = (i.right and 1 or 0) - (i.left and 1 or 0)
  adam.approach3(p, {p[1]+dx, p[2], p[3]}, 4)
  if adam.overlap3(p, {1,1,1}, gem, {1,1,1}) then
    s.score, s.sound = s.score + 1, 880
    s.sounds = {{key="blip"}}
    gem[1] = math.floor(adam.random(s)*9) - 4
    gem[3] = math.floor(adam.random(s)*5) - 2
  end
  return s
end
