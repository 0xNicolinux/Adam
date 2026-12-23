-- Interface: botões, arrastar e soltar, diálogo.

local function enabled(items, id)
  for i = 1, #items do
    local it = items[i]
    if not it.id then error("adam.menu: o item " .. i .. " não tem id", 3) end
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
  if not m or not items or not tap then error("adam.menu precisa de estado, itens e tap") end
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
  error("diálogo: operador desconhecido: " .. tostring(op))
end

local function effects(d, source)
  for k, v in pairs(source.set or {}) do d.vars[k] = v end
  for k, v in pairs(source.add or {}) do d.vars[k] = (d.vars[k] or 0) + v end
end

local function enter(graph, d, id)
  local node = graph.nodes[id]
  if not node then error("diálogo: nó não encontrado: " .. tostring(id)) end
  d.node, d.ended = id, nil
  effects(d, node)
end

local function visible(graph, d)
  local node = graph.nodes[d.node]
  if not node then error("diálogo: nó não encontrado: " .. tostring(d.node)) end
  local list = {}
  for _, c in ipairs(node.choices or {}) do
    local show = true
    for k, rule in pairs(c.when or {}) do
      if not compare(d.vars[k], rule) then show = false end
    end
    if show then list[#list+1] = c end
  end
  if node.choices and #node.choices > 0 and #list == 0 and not node.next then
    error("diálogo: beco sem saída em " .. d.node .. ": todas as escolhas estão escondidas")
  end
  return node, list
end

local function verify(graph)
  if not graph or not graph.nodes or not graph.start then
    error("diálogo: faltam start e nodes")
  end
  local function exists(to, from)
    if to and not graph.nodes[to] then
      error("diálogo: " .. from .. " aponta para um nó que não existe: " .. tostring(to))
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
    if not c then error("diálogo: escolha inválida: " .. tostring(n)) end
    effects(d, c)
    to = c.to
  end
  if not to then d.ended = true return false end
  enter(graph, d, to)
  return true
end
