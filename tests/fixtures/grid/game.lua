-- One turn per direction change. An idle frame releases the direction.
function step(s, input)
  local goal, wall, player = table.unpack(s.entities)
  local dx = (input.right and 1 or 0) - (input.left and 1 or 0)
  local dy = (input.down and 1 or 0) - (input.up and 1 or 0)
  local key = dx + 3 * dy
  if key ~= s.last and math.abs(dx) + math.abs(dy) == 1 and s.status ~= "WON" then
    local x, y = player.x + 40 * dx, player.y + 40 * dy
    if x >= 0 and x <= 920 and y >= 0 and y <= 500 and (x ~= wall.x or y ~= wall.y) then
      player.x, player.y, s.turn = x, y, s.turn + 1
      if x == goal.x and y == goal.y then s.status, s.sound = "WON", 880 end
    end
  end
  s.last = key
  return s
end
