-- Sweep against expanded static boxes. A parallel ray touching an edge slides
-- freely. Initial penetration belongs to adam.resolve, not the sweep.
local function interval(origin, delta, lo, hi)
  if delta > 0 then return (lo-origin)/delta, (hi-origin)/delta end
  if delta < 0 then return (hi-origin)/delta, (lo-origin)/delta end
  if origin <= lo or origin >= hi then return math.huge,-math.huge end
  return -math.huge,math.huge
end

function adam.sweep(e, dx, dy, walls)
  local hit
  for j=1,#walls do
    local wall = walls[j]
    local tx, ex = interval(e.x, dx, wall.x-e.w, wall.x+wall.w)
    local ty, ey = interval(e.y, dy, wall.y-e.h, wall.y+wall.h)
    local t = math.max(tx,ty)
    if t>=0 and t<=1 and t<math.min(ex,ey) and (not hit or t<hit.t) then
      local nx, ny = 0,0
      if tx >= ty then nx = dx>0 and -1 or 1 else ny = dy>0 and -1 or 1 end
      hit = {id=wall.id, index=j, t=t, nx=nx, ny=ny, x=e.x+t*dx, y=e.y+t*dy}
    end
  end
  return hit
end

function adam.raycast(x, y, dx, dy, walls)
  return adam.sweep({x=x,y=y,w=0,h=0},dx,dy,walls)
end

function adam.slide(e, dx, dy, walls)
  local contacts = {}
  for n=1,2 do
    if dx==0 and dy==0 then break end
    local hit = adam.sweep(e,dx,dy,walls)
    if not hit then
      e.x, e.y = e.x+dx, e.y+dy
      break
    end
    contacts[n] = hit
    local wall = walls[hit.index]
    if hit.nx ~= 0 then
      e.x, e.y = hit.nx<0 and wall.x-e.w or wall.x+wall.w, hit.y
      dx, dy = 0, dy*(1-hit.t)
      if e.body then e.body.vx = 0 end
    else
      e.x, e.y = hit.x, hit.ny<0 and wall.y-e.h or wall.y+wall.h
      dx, dy = dx*(1-hit.t), 0
      if e.body then e.body.vy = 0 end
    end
  end
  return contacts
end

