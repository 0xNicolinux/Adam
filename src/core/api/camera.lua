local function viewport(cam)
  local zoom = cam.zoom or 1
  if zoom <= 0 then error("invalid camera zoom") end
  return (cam.w or 960)/2, (cam.h or 540)/2, zoom
end

function adam.project(cam, x, y)
  local ox, oy, z = viewport(cam)
  return ox+(x-cam.x)*z, oy+(y-cam.y)*z
end

function adam.unproject(cam, x, y)
  local ox, oy, z = viewport(cam)
  return cam.x+(x-ox)/z, cam.y+(y-oy)/z
end

local function followAxis(pos, target, blend, origin, size, radius)
  local nextPos = pos + (target-pos)*blend
  if not size then return nextPos end
  if size <= 2*radius then return origin + size/2 end
  return adam.clamp(nextPos, origin+radius, origin+size-radius)
end

function adam.follow(cam, x, y, blend, bounds)
  local ox, oy, z = viewport(cam)
  blend, bounds = adam.clamp(blend or 1, 0, 1), bounds or {}
  cam.x = followAxis(cam.x, x, blend, bounds.x or 0, bounds.w, ox/z)
  cam.y = followAxis(cam.y, y, blend, bounds.y or 0, bounds.h, oy/z)
  return cam
end

