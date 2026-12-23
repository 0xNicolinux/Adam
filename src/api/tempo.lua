-- Tempo: toques, eventos, temporizadores, animação e estados. Tudo mora no estado, em
-- contagem de quadros, então save e replay continuam valendo.
local whole = adam.whole

-- Teclas que acabaram de ser pressionadas. Chame uma vez por step.
function adam.edges(s, input)
  local before, now, new, any = s.keys or {}, {}, {}, false
  for key, value in pairs(input) do
    if value == true then
      now[key], any = true, true
      if not before[key] then new[key] = true end
    end
  end
  s.keys = any and now or nil
  s.device = input.device -- nil no teclado; adam.icon desenha o botão certo
  return new
end

function adam.emit(s, name, data)
  if not name then error("adam.emit: falta o nome do evento") end
  s.events = s.events or {}
  s.events[#s.events + 1] = {name=name, data=data, frame=s.frame}
end
function adam.cancel(s, id)
  local timers = s.timers or {}
  for i = 1, #timers do
    if timers[i].id == id then
      table.remove(timers, i)
      if #timers == 0 then s.timers = nil end
      return true
    end
  end
  return false
end
function adam.schedule(s, id, delay, name, data, period)
  if not id or not name then error("adam.schedule: faltam o id e o nome do evento") end
  whole(delay, 0, "delay")
  if period ~= nil then whole(period, 1, "period") end
  adam.cancel(s, id)
  s.timers = s.timers or {}
  s.timers[#s.timers + 1] = {id=id, due=s.frame + delay, name=name, data=data, period=period}
end
-- Eventos deste passo: os emitidos e os temporizadores vencidos. Repetições perdidas viram
-- uma só, sem sair da cadência.
function adam.poll(s)
  local batch, timers, waiting = s.events or {}, s.timers or {}, {}
  s.events = nil
  for i = 1, #timers do
    local t = timers[i]
    if t.due <= s.frame then
      batch[#batch + 1] = {name=t.name, data=t.data, timer=t.id, frame=t.due}
      if t.period then t.due = t.due + (1 + (s.frame - t.due) // t.period) * t.period end
    end
    if t.due > s.frame then waiting[#waiting + 1] = t end
  end
  s.timers = #waiting > 0 and waiting or nil
  return batch
end

-- Recarga: true no máximo uma vez a cada interval quadros.
function adam.ready(obj, key, frame, interval)
  if frame < (obj[key] or 0) then return false end
  obj[key] = frame + interval
  return true
end

-- clip = {frames={...}, ticks=quadros por imagem, loop=false?}
function adam.animation(clip, tick)
  local frames = clip.frames
  if not frames or #frames == 0 then error("adam.animation: falta frames") end
  local phase = whole(tick, 0, "tick") // whole(clip.ticks or 1, 1, "ticks")
  local finished = clip.loop == false and phase >= #frames
  local index = finished and #frames or phase % #frames + 1
  return frames[index], index, finished
end

local curves = {
  linear=function(t) return t end,
  ["in"]=function(t) return t*t end,
  out=function(t) return t*(2 - t) end,
  smooth=function(t) return t*t*(3 - 2*t) end,
  back=function(t) t = t - 1 return 1 + t*t*(2.7*t + 1.7) end,
  bounce=function(t)
    if t < 1/2.75 then return 7.5625*t*t end
    if t < 2/2.75 then t = t - 1.5/2.75 return 7.5625*t*t + 0.75 end
    if t < 2.5/2.75 then t = t - 2.25/2.75 return 7.5625*t*t + 0.9375 end
    t = t - 2.625/2.75
    return 7.5625*t*t + 0.984375
  end,
}
function adam.tween(a, b, elapsed, duration, easing)
  if duration <= 0 then error("adam.tween: a duração precisa ser maior que zero") end
  local curve = curves[easing or "linear"]
  if not curve then error("adam.tween: curva desconhecida: " .. tostring(easing)) end
  return a + (b - a) * curve(adam.clamp(elapsed / duration, 0, 1))
end

-- Máquina de estados e transições. m = {name="titulo"} no estado.
function adam.go(m, name, frame)
  if not name then error("adam.go: falta o nome do estado") end
  m.name, m.since, m.to, m.start, m.duration = name, frame, nil, nil, nil
end

function adam.elapsed(m, frame) return frame - (m.since or 0) end

-- Troca com cobertura: o estado muda no meio dos duration quadros.
function adam.transition(m, name, frame, duration)
  if m.start then return false end
  m.to, m.start, m.duration = name, frame, whole(duration or 30, 2, "duration")
  return true
end

-- Chame uma vez por step. Devolve o nome do estado em que acabou de entrar.
-- Enquanto m.start existir, ignore as entradas do jogo.
function adam.update(m, frame)
  if not m.start then return nil end
  local t, entered = frame - m.start, nil
  if m.to and t >= m.duration // 2 then
    m.name, m.since, entered, m.to = m.to, frame, m.to, nil
  end
  if t >= m.duration then m.start, m.duration = nil, nil end
  return entered
end

-- Opacidade da cobertura (0 a 1), sem alterar nada: serve ao draw.lua.
function adam.cover(m, frame)
  if not m.start then return 0 end
  local half = m.duration / 2
  return adam.clamp(1 - math.abs(frame - m.start - half) / half, 0, 1)
end
