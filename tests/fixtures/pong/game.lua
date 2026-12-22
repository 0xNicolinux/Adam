-- Raquete e bola: o bastante para exercitar entradas, piloto e replay.
function step(s, i)
  local pad, ball = adam.find(s, "pad"), adam.find(s, "ball")
  local axis = (i.down and 1 or 0) - (i.up and 1 or 0) + (i.axis or 0)
  local target = i.auto and ball.y + 6 or i.mouse or pad.y + pad.h/2 + axis*7
  pad.y = adam.clamp(pad.y + adam.clamp(target - pad.y - pad.h/2, -7, 7), 0, 540 - pad.h)
  ball.x, ball.y = ball.x + ball.vx, ball.y + ball.vy
  if ball.y < 0 or ball.y > 528 then
    ball.y, ball.vy, s.sound = adam.clamp(ball.y, 0, 528), -ball.vy, 320
  end
  if ball.x > 940 then ball.x, ball.vx = 940, -ball.vx end
  if ball.vx < 0 and adam.overlap(ball, pad) then
    ball.x, ball.vx, s.score, s.sound = pad.x + pad.w, -ball.vx, s.score + 1, 620
  elseif ball.x < 0 then
    ball.x, ball.y, ball.vx = 474, 264, -5
  end
  return s
end
