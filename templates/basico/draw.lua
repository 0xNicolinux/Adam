-- Apresentação provisória: substitua conforme brief.json.
function draw(s)
  local t = s.theme
  local function c(name) return tonumber(t.colors[name], 16) end
  box(0, 0, 960, 540, c("background"))
  local e, goal = adam.find(s, "actor"), adam.find(s, "goal")
  box(goal.x, goal.y, goal.w, goal.h, c(s.won and "done" or "goal"))
  box(e.x, e.y, e.w, e.h, c("player"))
  text(24, 20, s.won and t.text.done or t.text.hint, c("text"), 24)
  if t.placeholder then text(24, 512, t.text.tag, c("text"), 15) end
end
