-- 3D positions are triples, unlike the top-left coordinates used in 2D.
function adam.distance3(a,b)
  return math.sqrt((a[1]-b[1])^2+(a[2]-b[2])^2+(a[3]-b[3])^2)
end

function adam.approach3(p,target,speed)
  if speed<0 then error("negative speed") end
  local d=adam.distance3(p,target)
  local fraction=d==0 and 1 or math.min(1,speed/(60*d))
  for k=1,3 do p[k]=p[k]+(target[k]-p[k])*fraction end
  return fraction==1
end

function adam.overlap3(a,sizeA,b,sizeB)
  for k=1,3 do
    if sizeA[k]<=0 or sizeB[k]<=0 then error("invalid box extent") end
    if 2*math.abs(a[k]-b[k])>=sizeA[k]+sizeB[k] then return false end
  end
  return true
end

