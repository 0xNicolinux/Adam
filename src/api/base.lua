-- Base de adam.*: percurso em ordem fixa, entidades, números e som.
adam = {}

-- Inteiro a partir de minimum, ou erro com o nome do campo.
local function whole(value, minimum, field)
  if math.type(value) == "float" and value % 1 == 0 then value = math.tointeger(value) end
  if math.type(value) ~= "integer" or value < minimum then
    error(field .. " precisa ser um inteiro a partir de " .. minimum)
  end
  return value
end
adam.whole = whole

-- O Lua não garante a ordem de pairs, e um replay depende dela. Aqui a ordem é sempre a
-- mesma: listas pela posição; o resto pelos números e depois pelos textos.
do
  local raw = next
  local function before(a, b)
    local ta, tb = type(a), type(b)
    if ta ~= tb then return ta < tb end
    return a < b
  end
  function pairs(t)
    local keys, n, kind = {}, 0, nil
    for k in raw, t do
      local own = type(k)
      if own ~= "string" and own ~= "number" then
        error("pairs só aceita chaves de texto ou número (há uma do tipo " .. own .. ")", 2)
      end
      if kind == nil then kind = own elseif kind ~= own then kind = "mixed" end
      n = n + 1
      keys[n] = k
    end
    if #t == n then for i = 1, n do keys[i] = i end
    elseif kind == "mixed" then table.sort(keys, before)
    else table.sort(keys) end
    local i = 0
    return function()
      while true do
        i = i + 1
        local k = keys[i]
        if k == nil then return nil end
        local v = t[k]
        if v ~= nil then return k, v end
      end
    end
  end
  function next(t, k)
    if k ~= nil then error("next(t, chave) não tem ordem fixa: use pairs", 2) end
    return raw(t)
  end
end

-- Entidades: tabelas {id=, x=, y=, w=, h=, ...} em s.entities. x e y são o canto superior
-- esquerdo.
function adam.find(s, id)
  for i = 1, #s.entities do
    if s.entities[i].id == id then return s.entities[i], i end
  end
end
function adam.spawn(s, e)
  if not e.id then error("adam.spawn: falta o id") end
  s.entities = s.entities or {}
  if adam.find(s, e.id) then error("adam.spawn: já existe " .. e.id) end
  s.entities[#s.entities + 1] = e
  return e
end
function adam.remove(s, id)
  local e, i = adam.find(s, id)
  if e then table.remove(s.entities, i) end
  return e
end
-- Chama fn(entidade, componente) para quem tem o campo. Percorre uma cópia: fn pode criar
-- e remover entidades.
function adam.each(s, component, fn)
  local list = table.move(s.entities, 1, #s.entities, 1, {})
  for i = 1, #list do
    if list[i][component] then fn(list[i], list[i][component]) end
  end
end

function adam.clamp(x, low, high) return math.max(low, math.min(high, x)) end
-- Direção unitária e comprimento.
function adam.normalize(x, y)
  local d = math.sqrt(x*x + y*y)
  if d == 0 then return 0, 0, 0 end
  return x/d, y/d, d
end
function adam.inside(r, x, y)
  return x ~= nil and y ~= nil and x >= r.x and x < r.x + r.w and y >= r.y and y < r.y + r.h
end
-- Encostar na borda não conta como sobreposição.
function adam.overlap(a, b)
  return a.x < b.x + b.w and b.x < a.x + a.w and a.y < b.y + b.h and b.y < a.y + a.h
end

-- Sorteio com semente em stream.seed, que mora no estado.
function adam.random(stream)
  local seed = whole(stream.seed or 1, 1, "seed")
  if seed >= 2147483647 then error("seed precisa ser menor que 2147483647") end
  stream.seed = seed * 48271 % 2147483647
  return stream.seed / 2147483647
end
function adam.shuffle(list, stream)
  for i = #list, 2, -1 do
    local j = math.floor(adam.random(stream) * i) + 1
    list[i], list[j] = list[j], list[i]
  end
  return list
end

-- Som. Cada chamada acrescenta um pedido a s.sounds, que vale por este passo.
local function sound(s, base, options)
  for k, v in pairs(options or {}) do base[k] = v end
  s.sounds = s.sounds or {}
  s.sounds[#s.sounds + 1] = base
end
-- key pode ser uma lista: sorteia um som diferente do anterior.
function adam.play(s, key, options) sound(s, {key=key}, options) end
function adam.tone(s, hz, options) sound(s, {wave="triangle", frequency=hz}, options) end
-- Para o grupo, ou tudo; fade em segundos.
function adam.hush(s, group, fade)
  sound(s, {stop=true, group=group, fade=fade})
  for id, loop in pairs(s.loops or {}) do
    if not group or (loop.group or "music") == group then s.loops[id] = nil end
  end
end
-- Um grupo inteiro: volume de 0 a 1 ou {gain=, muffle=, echo=}. Fica em s.mix até mudar.
function adam.mix(s, group, wanted)
  if type(wanted) ~= "table" then wanted = {gain=wanted} end
  s.mix = s.mix or {}
  local now = s.mix[group] or {}
  for k, v in pairs(wanted) do now[k] = v end
  s.mix[group] = now
end
-- Baixa um grupo de repente, como a música num impacto; volta sozinho em hold segundos.
function adam.duck(s, group, to, hold) sound(s, {duck=to or 0.3, group=group, hold=hold}) end
-- O que deve estar tocando em repetição: {key= ou layers={calma=1, luta=0}, volume, pitch, pan,
-- group, fade, from}. Fica em s.loops até mudar; nil para.
function adam.loop(s, id, wanted)
  s.loops = s.loops or {}
  if type(wanted) == "string" then wanted = {key=wanted} end
  s.loops[id] = wanted
end
