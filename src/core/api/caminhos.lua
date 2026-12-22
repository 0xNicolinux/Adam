-- Breadth-first search on a rectangular, unit-cost grid. The parent map doubles
-- as a visited set. A fixed neighbour order makes ties deterministic.
function adam.path(grid, sx, sy, gx, gy)
  if #grid == 0 then return nil end
  local w, h = #grid[1], #grid
  for row=2,h do
    if #grid[row] ~= w then error("grid must be rectangular") end
  end
  local function free(x,y)
    return x%1==0 and y%1==0 and x>=1 and x<=w and y>=1 and y<=h and grid[y][x]==0
  end
  if not free(sx,sy) or not free(gx,gy) then return nil end
  local start, goal = (sy-1)*w+sx, (gy-1)*w+gx
  local queue, parent, head = {start}, {[start]=0}, 1
  local function visit(key, from)
    if not parent[key] and grid[(key-1)//w+1][(key-1)%w+1]==0 then
      parent[key], queue[#queue+1] = from, key
    end
  end
  while head <= #queue and not parent[goal] do
    local at = queue[head]
    head = head+1
    if at%w ~= 0 then visit(at+1,at) end
    if at <= w*(h-1) then visit(at+w,at) end
    if (at-1)%w ~= 0 then visit(at-1,at) end
    if at > w then visit(at-w,at) end
  end
  if not parent[goal] then return nil end
  local path = {}
  while goal ~= 0 do
    path[#path+1] = {x=(goal-1)%w+1, y=(goal-1)//w+1}
    goal = parent[goal]
  end
  for i=1,#path//2 do
    local other = #path+1-i
    path[i],path[other] = path[other],path[i]
  end
  return path
end


-- Grade de custos: cada célula é o custo para entrar (> 0); 0 bloqueia.
local function dijkstra(grid, sx, sy, goal, budget)
  local w, h = #grid[1], #grid
  for row = 2, h do
    if #grid[row] ~= w then error("grid must be rectangular") end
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

-- Caminho de menor custo e o custo total, ou nil.
function adam.cheapest(grid, sx, sy, gx, gy)
  if #grid == 0 then return nil end
  local w, h = #grid[1], #grid
  if gx%1 ~= 0 or gy%1 ~= 0 or gx < 1 or gx > w or gy < 1 or gy > h then return nil end
  local goal = (gy-1)*w + gx
  local cost, parent = dijkstra(grid, sx, sy, goal)
  if not cost or not cost[goal] then return nil end
  local path, at = {}, goal
  while at do
    table.insert(path, 1, {x=(at-1)%w + 1, y=(at-1)//w + 1})
    at = parent[at]
  end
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
  if #points < 1 then error("empty route") end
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

-- Ondas: waves = {{delay=60, gap=30, units={"a","a","b"}}, ...}. w = {} no
-- estado. Chame por step; devolve o tipo a criar agora ou nil. Com alive > 0 a
-- onda seguinte espera. w.wave é a onda atual e w.done o fim das emissões.
function adam.waves(w, waves, alive)
  if w.done then return nil end
  w.wave, w.next = w.wave or 1, w.next or 1
  local wave = waves[w.wave]
  if not wave then w.done = true return nil end
  if not wave.units or #wave.units == 0 then error("wave " .. w.wave .. " without units") end
  if not w.wait then w.wait = wave.delay or 0 end
  if w.next == 1 and w.wave > 1 and (alive or 0) > 0 then return nil end
  if w.wait > 0 then w.wait = w.wait - 1 return nil end
  local unit = wave.units[w.next]
  w.next, w.wait = w.next + 1, wave.gap or 30
  if w.next > #wave.units then
    w.next, w.wait = 1, nil
    if w.wave == #waves then w.done = true else w.wave = w.wave + 1 end
  end
  return unit
end

-- Alvo ao alcance, medido entre centros. mode: "near" (padrão), "first" (quem
-- andou mais na rota) ou "weak" (menor hp).
function adam.target(from, list, range, mode)
  mode = mode or "near"
  local x, y = from.x + (from.w or 0)/2, from.y + (from.h or 0)/2
  local best, score
  for i = 1, #list do
    local e = list[i]
    local d = math.sqrt((e.x + (e.w or 0)/2 - x)^2 + (e.y + (e.h or 0)/2 - y)^2)
    if d <= range then
      local value
      if mode == "near" then value = d
      elseif mode == "first" then value = -(e.travel or 0)
      elseif mode == "weak" then value = e.hp or 0
      else error("unknown target mode " .. tostring(mode)) end
      if not score or value < score then best, score = e, value end
    end
  end
  return best
end

-- Recarga: true no máximo uma vez a cada interval quadros.
function adam.ready(obj, key, frame, interval)
  if frame < (obj[key] or 0) then return false end
  obj[key] = frame + interval
  return true
end
