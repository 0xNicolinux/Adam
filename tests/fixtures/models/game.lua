function step(s, i)
  if i.right then
    local p = adam.find(s, "side").position
    p[1] = p[1] + 0.1
  end
  return s
end
