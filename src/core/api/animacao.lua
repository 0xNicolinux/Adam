-- Sampling is stateless so re-rendering a paused frame is safe.
function adam.animation(clip, tick)
  local frames = clip.frames
  if not frames or #frames == 0 then error("missing animation frames") end
  local ticks = whole(clip.ticks or 1, 1, "frame duration")
  local phase = whole(tick, 0, "animation tick") // ticks
  local finished = clip.loop == false and phase >= #frames
  local index = finished and #frames or (phase % #frames + 1)
  return frames[index], index, finished
end

function adam.tween(a, b, elapsed, duration, easing)
  if duration <= 0 then error("invalid tween duration") end
  local t = adam.clamp(elapsed / duration, 0, 1)
  if easing == "smooth" then t = t*t*(3-2*t)
  elseif easing == "in" then t = t*t
  elseif easing == "out" then t = t*(2-t)
  elseif easing and easing ~= "linear" then error("unknown easing") end
  return a+(b-a)*t
end

