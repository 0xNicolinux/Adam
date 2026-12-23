-- Mapa: câmera, colisão, caminhos, rotas e partículas.
local whole = adam.whole

local function viewport(cam)
  local zoom = cam.zoom or 1
  if zoom <= 0 then error("câmera: zoom precisa ser maior que zero") end
  return (cam.w or 960)/2, (cam.h or 540)/2, zoom
end
-- Do mundo para a tela e de volta. cam = {x=, y=, zoom=, w=, h=} olha para o centro.
-- depth é a profundidade da camada: 1 no plano do jogo, menor longe, maior na frente.
function adam.project(cam, x, y, depth)
  local ox, oy, z = viewport(cam)
  local d = depth or 1
  return ox + (x - cam.x*d)*z, oy + (y - cam.y*d)*z
end
function adam.unproject(cam, x, y, depth)
  local ox, oy, z = viewport(cam)
  local d = depth or 1
  return cam.x*d + (x - ox)/z, cam.y*d + (y - oy)/z
end
-- Aproxima a câmera do alvo (blend de 0 a 1) sem mostrar fora de bounds.
local function followAxis(pos, target, blend, origin, size, radius)
  local to = pos + (target - pos)*blend
  if not size then return to end
  if size <= 2*radius then return origin + size/2 end
  return adam.clamp(to, origin + radius, origin + size - radius)
end
function adam.follow(cam, x, y, blend, bounds)
  local ox, oy, z = viewport(cam)
  blend, bounds = adam.clamp(blend or 1, 0, 1), bounds or {}
  cam.x = followAxis(cam.x, x, blend, bounds.x or 0, bounds.w, ox/z)
  cam.y = followAxis(cam.y, y, blend, bounds.y or 0, bounds.h, oy/z)
  return cam
end

-- Mapas em texto: uma linha por fileira. '#' é sólido.
function adam.walls(map, size, solid)
  solid = solid or "#"
  local walls = {}
  for row, line in ipairs(map) do
    local col = 1
    while col <= #line do
      if line:sub(col, col) == solid then
        local first = col
        while line:sub(col + 1, col + 1) == solid do col = col + 1 end
        walls[#walls + 1] = {x=(first - 1)*size, y=(row - 1)*size, w=(col - first + 1)*size, h=size}
      end
      col = col + 1
    end
  end
  return walls
end
function adam.marks(map, size, symbol)
  local found = {}
  for row, line in ipairs(map) do
    for col = 1, #line do
      if line:sub(col, col) == symbol then
        found[#found + 1] = {x=(col - 1)*size, y=(row - 1)*size, col=col, row=row}
      end
    end
  end
  return found
end
-- Grade de custos para adam.path: 1 onde se anda, 0 no sólido.
function adam.grid(map, solid)
  solid = solid or "#"
  local grid = {}
  for row, line in ipairs(map) do
    grid[row] = {}
    for col = 1, #line do grid[row][col] = line:sub(col, col) == solid and 0 or 1 end
  end
  return grid
end

function adam.integrate(e, dt)
  local b = e.body
  b.vx, b.vy = (b.vx or 0) + (b.ax or 0)*dt, (b.vy or 0) + (b.ay or 0)*dt
  e.x, e.y = e.x + b.vx*dt, e.y + b.vy*dt
  return e
end
-- Tira e de dentro da parede pelo lado mais curto e rebate a velocidade.
function adam.resolve(e, wall, restitution)
  if not adam.overlap(e, wall) then return false end
  local dx, dy = e.x + e.w/2 - wall.x - wall.w/2, e.y + e.h/2 - wall.y - wall.h/2
  local px, py = (e.w + wall.w)/2 - math.abs(dx), (e.h + wall.h)/2 - math.abs(dy)
  local axis, v, depth, sign = "x", "vx", px, dx < 0 and -1 or 1
  if py < px then axis, v, depth, sign = "y", "vy", py, dy < 0 and -1 or 1 end
  e[axis] = e[axis] + depth*sign
  if e.body and (e.body[v] or 0)*sign < 0 then e.body[v] = -e.body[v]*(restitution or 0) end
  return true
end

-- Primeiro contato de e ao andar (dx, dy). Raio paralelo que só encosta na borda passa. Quem
-- já começa dentro da parede é caso para adam.resolve.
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

-- Grade de custos: cada célula é o custo para entrar (> 0); 0 bloqueia.
local function dijkstra(grid, sx, sy, goal, budget)
  local w, h = #grid[1], #grid
  for row = 2, h do
    if #grid[row] ~= w then error("a grade precisa ser retangular") end
  end
  if sx%1 ~= 0 or sy%1 ~= 0 or sx < 1 or sx > w or sy < 1 or sy > h then return nil end
  local start = (sy-1)*w + sx
  local cost, parent, done, order = {[start]=0}, {}, {}, {}
  -- Heap binário de {custo, ordem de inserção, célula}: empates determinísticos.
  local heap, serial = {{0, 0, start}}, 0
  local function less(a, b) return a[1] < b[1] or (a[1] == b[1] and a[2] < b[2]) end
  local function push(item)
    local i = #heap + 1
    while i > 1 and less(item, heap[i//2]) do heap[i], i = heap[i//2], i//2 end
    heap[i] = item
  end
  local function pop()
    local top, last = heap[1], table.remove(heap)
    local n, i = #heap, 1
    if n == 0 then return top end
    while 2*i <= n do
      local c = 2*i
      if c < n and less(heap[c+1], heap[c]) then c = c + 1 end
      if not less(heap[c], last) then break end
      heap[i], i = heap[c], c
    end
    heap[i] = last
    return top
  end
  local function visit(key, from)
    local price = grid[(key-1)//w + 1][(key-1)%w + 1]
    if type(price) ~= "number" or price <= 0 then return end
    local total = cost[from] + price
    if done[key] or (budget and total > budget) or (cost[key] and cost[key] <= total) then return end
    cost[key], parent[key], serial = total, from, serial + 1
    push({total, serial, key})
  end
  while #heap > 0 do
    local at = pop()[3]
    if not done[at] then
      done[at], order[#order+1] = true, at
      if at == goal then break end
      if at%w ~= 0 then visit(at+1, at) end
      if at <= w*(h-1) then visit(at+w, at) end
      if (at-1)%w ~= 0 then visit(at-1, at) end
      if at > w then visit(at-w, at) end
    end
  end
  return cost, parent, order, w
end

local function rectangular(grid)
  for row = 2, #grid do
    if #grid[row] ~= #grid[1] then error("a grade precisa ser retangular") end
  end
  return #grid > 0 and #grid[1] or 0, #grid
end
-- Caminho de menor custo {{x=,y=},...}, com as pontas, e o custo total. nil se não houver.
-- grid[linha][coluna] é o custo para entrar na célula; 0 bloqueia.
function adam.path(grid, sx, sy, gx, gy)
  local w, h = rectangular(grid)
  local function open(x, y)
    return x%1 == 0 and y%1 == 0 and x >= 1 and x <= w and y >= 1 and y <= h and grid[y][x] ~= 0
  end
  if not open(sx, sy) or not open(gx, gy) then return nil end
  local goal = (gy - 1)*w + gx
  local cost, parent = dijkstra(grid, sx, sy, goal)
  if not cost[goal] then return nil end
  local path, at = {}, goal
  while at do
    path[#path + 1] = {x=(at - 1)%w + 1, y=(at - 1)//w + 1}
    at = parent[at]
  end
  for i = 1, #path//2 do path[i], path[#path + 1 - i] = path[#path + 1 - i], path[i] end
  return path, cost[goal]
end
-- Alcance de movimento: células {x,y,cost} com custo até budget, da mais
-- barata para a mais cara. A origem vem primeiro.
function adam.reach(grid, sx, sy, budget)
  if #grid == 0 then return {} end
  local cost, _, order, w = dijkstra(grid, sx, sy, nil, budget)
  local cells = {}
  if not cost then return cells end
  for i = 1, #order do
    local at = order[i]
    cells[i] = {x=(at-1)%w + 1, y=(at-1)//w + 1, cost=cost[at]}
  end
  return cells
end

-- Anda por uma rota de pontos {x,y} a speed unidades por segundo. Guarda o
-- próximo ponto em e.leg e a distância andada em e.travel. true no fim.
function adam.route(e, points, speed)
  if #points < 1 then error("adam.route: a rota precisa de pontos") end
  if not e.leg then
    e.x, e.y, e.leg, e.travel = points[1].x, points[1].y, 2, 0
  end
  local left = speed / 60
  while e.leg <= #points do
    local p = points[e.leg]
    local ux, uy, d = adam.normalize(p.x - e.x, p.y - e.y)
    if d > left then
      e.x, e.y, e.travel = e.x + ux*left, e.y + uy*left, e.travel + left
      return false
    end
    e.x, e.y, e.leg, e.travel = p.x, p.y, e.leg + 1, e.travel + d
    left = left - d
  end
  return true
end

-- Partículas em fx.particles. fx guarda a própria semente, para o efeito não mexer no jogo.
function adam.burst(fx, count, options)
  local o = options or {}
  local list = fx.particles or {}
  local capacity = whole(fx.capacity or 128, 1, "capacity")
  local added = math.max(0, math.min(whole(count,0,"count"), capacity-#list))
  local life = whole(o.life or 30, 1, "life")
  for i=1,added do
    local angle = (o.angle or 0) + (adam.random(fx)-0.5)*(o.spread or 2*math.pi)
    local speed = (o.speed or 90)*(1+(adam.random(fx)-0.5)*(o.variation or 0))
    local p = {
      x=(o.x or 0)+(o.width and (adam.random(fx)-0.5)*o.width or 0),
      y=(o.y or 0)+(o.height and (adam.random(fx)-0.5)*o.height or 0), vx=speed*math.cos(angle), vy=speed*math.sin(angle),
      gravity=o.gravity or 0, life=life, size=o.size or 2, color=o.color or 0xffffff
    }
    -- Só o que foi pedido entra no estado, para o save continuar pequeno.
    p.drag, p.size_end, p.color_end, p.image = o.drag, o.size_end, o.color_end, o.image
    if o.spin then p.angle, p.spin = adam.random(fx)*360, (adam.random(fx)*2-1)*o.spin end
    if o.size_end or o.color_end or o.fade then p.total, p.fade = life, o.fade end
    list[#list+1] = p
  end
  fx.particles = #list > 0 and list or nil
  return added
end

function adam.particles(fx)
  local list, kept = fx.particles or {}, 0
  for i=1,#list do
    local p = list[i]
    p.life = p.life-1
    if p.life > 0 then
      p.vy = p.vy+p.gravity/60
      if p.drag then
        local keep = math.max(0, 1-p.drag/60)
        p.vx, p.vy = p.vx*keep, p.vy*keep
      end
      if p.spin then p.angle = p.angle+p.spin/60 end
      p.x, p.y = p.x+p.vx/60, p.y+p.vy/60
      kept = kept+1
      list[kept] = p
    end
  end
  for i=#list,kept+1,-1 do list[i] = nil end
  fx.particles = kept > 0 and list or nil
  return kept
end

local function blendColor(a, b, t)
  local out = 0
  for shift=16,0,-8 do
    local from, to = (a >> shift) & 255, (b >> shift) & 255
    out = out << 8 | math.floor(from+(to-from)*t+0.5)
  end
  return out
end

-- Para draw.lua: desenha as partículas com imagem, giro, cor e tamanho finais.
function adam.draw_particles(fx)
  for _, p in ipairs(fx.particles or {}) do
    local size, color, alpha = p.size, p.color, 1
    if p.total then
      local t = 1-p.life/p.total
      if p.size_end then size = size+(p.size_end-size)*t end
      if p.color_end then color = blendColor(p.color, p.color_end, t) end
      if p.fade then alpha = 1-t end
    end
    if p.image then
      image(p.image, p.x-size/2, p.y-size/2, size, size, {angle=p.angle, tint=color, alpha=alpha})
    elseif p.angle then
      transform(p.x, p.y, p.angle, 1, function() box(-size/2, -size/2, size, size, color, alpha) end)
    else
      circle(p.x, p.y, size/2, color, alpha)
    end
  end
end
