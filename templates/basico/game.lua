function step(s, input)
  local e = adam.find(s, "actor")
  local dx, dy = adam.normalize((input.right and 1 or 0) - (input.left and 1 or 0),
                                (input.down and 1 or 0) - (input.up and 1 or 0))
  e.x = adam.clamp(e.x + dx*4, 0, 960 - e.w)
  e.y = adam.clamp(e.y + dy*4, 0, 540 - e.h)
  if not s.won and adam.overlap(e, adam.find(s, "goal")) then
    s.won = true
    adam.tone(s, 880, {duration=0.3})
  end
  return s
end
