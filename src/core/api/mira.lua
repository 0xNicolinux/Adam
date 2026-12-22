-- Ponto do plano horizontal y=height sob o ponteiro, em 960x540. Use os mesmos
-- eye, target e fov passados a gfx.camera com perspectiva.
function adam.pick(eye, target, fov, px, py, height)
  local function unit(x,y,z)
    local d = math.sqrt(x*x+y*y+z*z)
    if d == 0 then error("invalid camera") end
    return x/d, y/d, z/d
  end
  local fx,fy,fz = unit(target[1]-eye[1], target[2]-eye[2], target[3]-eye[3])
  local rx,ry,rz = unit(-fz, 0, fx)
  local ux,uy,uz = ry*fz-rz*fy, rz*fx-rx*fz, rx*fy-ry*fx
  local t = math.tan(math.rad(fov)/2)
  local a, b = (px/480 - 1)*t*16/9, (1 - py/270)*t
  local dx,dy,dz = fx+rx*a+ux*b, fy+ry*a+uy*b, fz+rz*a+uz*b
  if math.abs(dy) < 1e-9 then return nil end
  local k = ((height or 0) - eye[2]) / dy
  if k <= 0 then return nil end
  return {eye[1]+dx*k, eye[2]+dy*k, eye[3]+dz*k}
end
