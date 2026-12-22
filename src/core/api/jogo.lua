-- Toques novos neste passo. Chame uma vez por step: a memória fica em s.keys,
-- então replay e save continuam valendo.
function adam.edges(s, input)
  local before, now, new, any = s.keys or {}, {}, {}, false
  for key, value in pairs(input) do
    if value == true then
      now[key], any = true, true
      if not before[key] then new[key] = true end
    end
  end
  s.keys = any and now or nil
  return new
end

-- Converte linhas de texto em paredes. '#' é sólido; vizinhos na mesma linha
-- viram uma parede só. O resultado serve a adam.slide e adam.sweep.
function adam.walls(map, size, solid)
  solid = solid or "#"
  local walls = {}
  for row, line in ipairs(map) do
    local col = 1
    while col <= #line do
      if line:sub(col, col) == solid then
        local first = col
        while line:sub(col + 1, col + 1) == solid do col = col + 1 end
        walls[#walls + 1] = {
          x = (first - 1) * size, y = (row - 1) * size,
          w = (col - first + 1) * size, h = size
        }
      end
      col = col + 1
    end
  end
  return walls
end

-- Posições dos símbolos de um mapa de texto, no canto superior esquerdo.
function adam.marks(map, size, symbol)
  local found = {}
  for row, line in ipairs(map) do
    for col = 1, #line do
      if line:sub(col, col) == symbol then
        found[#found + 1] = {x=(col-1)*size, y=(row-1)*size, col=col, row=row}
      end
    end
  end
  return found
end

function adam.normalize(x, y)
  local d = math.sqrt(x*x + y*y)
  if d == 0 then return 0, 0, 0 end
  return x/d, y/d, d
end


-- Retângulo {x,y,w,h} que contém o ponto.
function adam.inside(r, x, y)
  return x ~= nil and y ~= nil and x >= r.x and x < r.x + r.w and y >= r.y and y < r.y + r.h
end

local function enabled(items, id)
  for i = 1, #items do
    local it = items[i]
    if not it.id then error("menu item " .. i .. " without id", 3) end
    if not it.disabled and (id == nil or it.id == id) then return it, i end
  end
end

-- Vizinho na direção pedida; sem vizinho, dá a volta pelo lado oposto.
local function neighbour(items, at, index, dx, dy)
  if not at.x then
    local step = (dx + dy) > 0 and 1 or -1
    for n = 1, #items do
      local it = items[(index - 1 + step * n) % #items + 1]
      if not it.disabled then return it end
    end
  end
  local best, bestScore, far, farScore
  for i = 1, #items do
    local it = items[i]
    if not it.disabled and it ~= at then
      local ox = it.x + it.w/2 - at.x - at.w/2
      local oy = it.y + it.h/2 - at.y - at.h/2
      local along, across = ox*dx + oy*dy, math.abs(ox*dy - oy*dx)
      if along > 0 then
        local score = along + 2*across
        if not bestScore or score < bestScore then best, bestScore = it, score end
      elseif along < 0 then
        local score = along + 2*across
        if not farScore or score < farScore then far, farScore = it, score end
      end
    end
  end
  return best or far or at
end

-- Menu ou botões por teclado, controle e mouse. m é uma tabela guardada no
-- estado; tap vem de adam.edges. Devolve o id acionado neste passo, ou nil.
-- O foco fica em m.focus para o draw.lua destacar.
function adam.menu(m, items, tap, input)
  if not m or not items or not tap then error("adam.menu needs state, items and tap") end
  local at, index = enabled(items, m.focus)
  if not at then at, index = enabled(items) end
  if not at then m.focus = nil return nil end
  local px, py = input and input.pointerX, input and input.pointerY
  local over
  for i = 1, #items do
    local it = items[i]
    if it.x and not it.disabled and adam.inside(it, px, py) then over = it end
  end
  -- O mouse parado não rouba o foco do teclado.
  if over and (px ~= m.px or py ~= m.py) then at = over end
  m.px, m.py = px, py
  if tap.click and over then
    m.focus = over.id
    return over.id
  end
  local dx = (tap.right and 1 or 0) - (tap.left and 1 or 0)
  local dy = (tap.down and 1 or 0) - (tap.up and 1 or 0)
  if dy ~= 0 then dx = 0 end
  if dx ~= 0 or dy ~= 0 then
    for i = 1, #items do if items[i] == at then index = i end end
    at = neighbour(items, at, index, dx, dy)
  end
  m.focus = at.id
  if tap.action or tap.start then return at.id end
end

-- Arrastar e soltar. items e zones são retângulos com id; o último fica por cima.
-- Enquanto arrasta, d.id, d.x e d.y dizem o que desenhar. Ao soltar devolve
-- (id do item, id da zona ou nil).
function adam.drag(d, tap, input, items, zones)
  local px, py = input.pointerX or d.px, input.pointerY or d.py
  d.px, d.py = px, py
  if not d.id then
    if not tap.click then return nil end
    for i = #items, 1, -1 do
      local it = items[i]
      if not it.disabled and adam.inside(it, px, py) then
        d.id, d.x, d.y, d.dx, d.dy = it.id, it.x, it.y, px - it.x, py - it.y
        break
      end
    end
    return nil
  end
  d.x, d.y = px - d.dx, py - d.dy
  if input.click then return nil end
  local id, zone = d.id, nil
  for i = #(zones or {}), 1, -1 do
    if adam.inside(zones[i], px, py) then zone = zones[i].id break end
  end
  d.id, d.x, d.y, d.dx, d.dy = nil, nil, nil, nil, nil
  return id, zone
end

-- Máquina de estados e transições. m = {name="titulo"} no estado.
function adam.go(m, name, frame)
  if not name then error("missing state name") end
  m.name, m.since, m.to, m.start, m.duration = name, frame, nil, nil, nil
end

function adam.elapsed(m, frame) return frame - (m.since or 0) end

-- Troca com cobertura: o estado muda no meio dos duration quadros.
function adam.transition(m, name, frame, duration)
  if m.start then return false end
  m.to, m.start, m.duration = name, frame, whole(duration or 30, 2, "transition duration")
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

-- Diálogo com escolhas. graph = {start="id", nodes={id={who=, text=, next=,
-- set={}, add={}, choices={{text=, to=, when={}, set={}, add={}}}}}}.
-- d = {} no estado guarda nó atual e variáveis (d.vars).
local function compare(have, rule)
  if type(rule) ~= "table" then
    if have == nil then
      if type(rule) == "number" then have = 0 elseif rule == false then have = false end
    end
    return have == rule
  end
  local op, want = rule[1], rule[2]
  if have == nil then have = type(want) == "number" and 0 or false end
  if op == "~=" then return have ~= want end
  if op == "==" then return have == want end
  if op == ">=" then return have >= want end
  if op == "<=" then return have <= want end
  if op == ">" then return have > want end
  if op == "<" then return have < want end
  error("unknown dialogue operator " .. tostring(op))
end

local function effects(d, source)
  for k, v in pairs(source.set or {}) do d.vars[k] = v end
  for k, v in pairs(source.add or {}) do d.vars[k] = (d.vars[k] or 0) + v end
end

local function enter(graph, d, id)
  local node = graph.nodes[id]
  if not node then error("dialogue node not found: " .. tostring(id)) end
  d.node, d.ended = id, nil
  effects(d, node)
end

local function visible(graph, d)
  local node = graph.nodes[d.node]
  if not node then error("dialogue node not found: " .. tostring(d.node)) end
  local list = {}
  for _, c in ipairs(node.choices or {}) do
    local show = true
    for k, rule in pairs(c.when or {}) do
      if not compare(d.vars[k], rule) then show = false end
    end
    if show then list[#list+1] = c end
  end
  if node.choices and #node.choices > 0 and #list == 0 and not node.next then
    error("dialogue dead end at node " .. d.node .. ": every choice is hidden")
  end
  return node, list
end

local function verify(graph)
  if not graph or not graph.nodes or not graph.start then
    error("dialogue needs start and nodes")
  end
  local function exists(to, from)
    if to and not graph.nodes[to] then
      error("dialogue node " .. from .. " points to missing node " .. tostring(to))
    end
  end
  for id, node in pairs(graph.nodes) do
    exists(node.next, id)
    for _, c in ipairs(node.choices or {}) do exists(c.to, id) end
  end
end

-- Nó atual: {id, who, text, choices={textos visíveis}, ended}.
function adam.talk(graph, d)
  if not d.node then
    verify(graph)
    d.vars = d.vars or {}
    enter(graph, d, graph.start)
  end
  d.vars = d.vars or {}
  local node, list = visible(graph, d)
  local texts = {}
  for i = 1, #list do texts[i] = list[i].text end
  return {id=d.node, who=node.who, text=node.text, choices=texts, ended=d.ended}
end

-- Escolhe a opção visível n; sem opções, chame sem n para seguir node.next.
-- Devolve false quando a conversa acabou.
function adam.choose(graph, d, n)
  adam.talk(graph, d)
  local node, list = visible(graph, d)
  local to = node.next
  if #list > 0 then
    local c = list[n]
    if not c then error("invalid dialogue choice " .. tostring(n)) end
    effects(d, c)
    to = c.to
  end
  if not to then d.ended = true return false end
  enter(graph, d, to)
  return true
end

-- Inventário: lista de {id, n} na ordem em que os itens chegaram.
function adam.count(inv, id)
  for i = 1, #inv do if inv[i].id == id then return inv[i].n end end
  return 0
end

-- slots limita os tipos diferentes. Devolve false se não coube.
function adam.give(inv, id, n, slots)
  n = whole(n or 1, 1, "item amount")
  if not id then error("missing item id") end
  for i = 1, #inv do
    if inv[i].id == id then inv[i].n = inv[i].n + n return true end
  end
  if slots and #inv >= slots then return false end
  inv[#inv+1] = {id=id, n=n}
  return true
end

-- Retira tudo ou nada.
function adam.take(inv, id, n)
  n = whole(n or 1, 1, "item amount")
  for i = 1, #inv do
    if inv[i].id == id then
      if inv[i].n < n then return false end
      inv[i].n = inv[i].n - n
      if inv[i].n == 0 then table.remove(inv, i) end
      return true
    end
  end
  return false
end

-- Recorde e progresso que sobrevivem à partida: ficam em s.persist, que a
-- janela grava em disco e recarrega. Devolve true quando houve melhora.
function adam.record(s, key, value, better)
  better = better or "max"
  if better ~= "max" and better ~= "min" then error("record uses max or min") end
  s.persist = s.persist or {}
  local old = s.persist[key]
  if old ~= nil and ((better == "max" and value <= old) or (better == "min" and value >= old)) then
    return false
  end
  s.persist[key] = value
  return true
end
