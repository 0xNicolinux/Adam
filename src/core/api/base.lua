-- Embedded in adam_core. Coordinates are in world units, time in seconds.
adam = {}
function adam.find(s, id)
  for j=1,#s.entities do
    if s.entities[j].id == id then return s.entities[j],j end
  end
end
function adam.spawn(s, e)
  if not e.id or adam.find(s,e.id) then error("missing or duplicate entity id") end
  s.entities[#s.entities+1]=e
  return e
end
function adam.remove(s, id)
  local e,j=adam.find(s,id)
  if e then table.remove(s.entities,j) end
  return e
end
function adam.each(s, component, fn)
  for j=1,#s.entities do
    local e=s.entities[j]
    if e[component] then fn(e,e[component]) end
  end
end
function adam.clamp(x,lo,hi) return math.max(lo,math.min(hi,x)) end
function adam.overlap(a,b)
  return a.x<b.x+b.w and b.x<a.x+a.w and a.y<b.y+b.h and b.y<a.y+a.h
end
function adam.integrate(e,dt)
  local b=e.body
  b.vx=(b.vx or 0)+(b.ax or 0)*dt
  b.vy=(b.vy or 0)+(b.ay or 0)*dt
  e.x=e.x+b.vx*dt
  e.y=e.y+b.vy*dt
  return e
end
-- Resolve the least penetration against a static box.
function adam.resolve(e,wall,restitution)
  if not adam.overlap(e,wall) then return false end
  local dx,dy=e.x+e.w/2-wall.x-wall.w/2,e.y+e.h/2-wall.y-wall.h/2
  local px,py=(e.w+wall.w)/2-math.abs(dx),(e.h+wall.h)/2-math.abs(dy)
  local axis,v,depth,sign="x","vx",px,dx<0 and -1 or 1
  if py<px then axis,v,depth,sign="y","vy",py,dy<0 and -1 or 1 end
  e[axis]=e[axis]+depth*sign
  if (e.body[v] or 0)*sign<0 then e.body[v]=-e.body[v]*(restitution or 0) end
  return true
end

