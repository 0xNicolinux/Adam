-- Narrativa com escolhas. A história fica em scene.json (story); o estado da
-- conversa em s.talk; os botões em s.buttons, lidos também pelo draw.lua.
local function button(id, label, n, total)
  return {id=id, label=label, x=200, y=512 - (total - n + 1)*46, w=560, h=40}
end

local function layout(s)
  local t = s.theme.text
  if s.phase == "title" then s.buttons = {button("start", t.start, 1, 1)}
  elseif s.phase == "end" then s.buttons = {button("again", t.again, 1, 1)}
  else
    s.view = adam.talk(s.story, s.talk)
    s.buttons = {}
    for i, label in ipairs(s.view.choices) do
      s.buttons[i] = button(tostring(i), label, i, #s.view.choices)
    end
    if #s.view.choices == 0 then s.buttons[1] = button("next", t.next, 1, 1) end
  end
end

function step(s, input)
  s.menu, s.talk = s.menu or {}, s.talk or {}
  local tap = adam.edges(s, input)
  if tap.restart then s.phase, s.talk, s.menu, s.view = "title", {}, {}, nil end
  layout(s)
  local chosen = adam.menu(s.menu, s.buttons, tap, input)
  if not chosen then return s end
  adam.tone(s, 520)
  if chosen == "start" then s.phase, s.talk = "play", {}
  elseif chosen == "again" then s.phase, s.view = "title", nil
  elseif not adam.choose(s.story, s.talk, tonumber(chosen)) then
    s.phase = "end"
    -- finais descobertos sobrevivem entre partidas
    adam.record(s, "final_" .. s.talk.node, 1)
  end
  s.menu = {px=input.pointerX, py=input.pointerY}
  layout(s)
  -- deixa um botão em foco já no primeiro quadro da tela nova
  adam.menu(s.menu, s.buttons, {}, input)
  return s
end
