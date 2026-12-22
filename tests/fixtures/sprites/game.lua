function step(s, i)
  local hero = adam.find(s, "hero")
  if i.right then
    hero.x = hero.x + 4
    s.sounds = {{key="blip", volume=0.5, pan=-0.5}, {group="music", stop=true}}
    s.tone = 110
  end
  return s
end
