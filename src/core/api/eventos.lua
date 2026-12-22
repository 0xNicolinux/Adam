-- Keep all pending work in the scene. No Lua closures cross the JSON boundary.
local function whole(value, minimum, field)
  if not value or value < minimum or value % 1 ~= 0 then
    error("invalid " .. field)
  end
  return value
end

function adam.emit(s, name, data)
  if not name then error("missing event name") end
  s.events = s.events or {}
  s.events[#s.events + 1] = {name=name, data=data, frame=s.frame}
end

function adam.cancel(s, id)
  local timers = s.timers
  if not timers then return false end
  for i=1,#timers do
    if timers[i].id == id then
      table.remove(timers, i)
      if #timers == 0 then s.timers = nil end
      return true
    end
  end
  return false
end

function adam.schedule(s, id, delay, name, data, period)
  if not id or not name then error("missing timer id or event name") end
  whole(delay, 0, "delay")
  if period ~= nil then whole(period, 1, "period") end
  adam.cancel(s, id)
  s.timers = s.timers or {}
  s.timers[#s.timers + 1] = {
    id=id, due=s.frame+delay, name=name, data=data, period=period
  }
end

-- A late poll coalesces missed repetitions, preserving the original cadence.
function adam.poll(s)
  local batch, timers = s.events or {}, s.timers
  s.events = nil
  if not timers then return batch end
  local nextTimers = {}
  for i=1,#timers do
    local t = timers[i]
    if t.due <= s.frame then
      batch[#batch+1] = {name=t.name, data=t.data, timer=t.id, frame=t.due}
      if t.period then
        t.due = t.due + (1 + (s.frame - t.due) // t.period) * t.period
      end
    end
    if t.due > s.frame then nextTimers[#nextTimers+1] = t end
  end
  s.timers = #nextTimers > 0 and nextTimers or nil
  return batch
end

