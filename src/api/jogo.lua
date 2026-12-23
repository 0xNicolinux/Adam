-- Peças de gênero: itens, cartas, ondas, alvos e recordes.
local whole = adam.whole

-- Inventário: lista de {id, n} na ordem em que os itens chegaram.
function adam.count(inv, id)
  for i = 1, #inv do if inv[i].id == id then return inv[i].n end end
  return 0
end

-- slots limita os tipos diferentes. Devolve false se não coube.
function adam.give(inv, id, n, slots)
  n = whole(n or 1, 1, "a quantidade")
  if not id then error("inventário: falta o id do item") end
  for i = 1, #inv do
    if inv[i].id == id then inv[i].n = inv[i].n + n return true end
  end
  if slots and #inv >= slots then return false end
  inv[#inv+1] = {id=id, n=n}
  return true
end

-- Retira tudo ou nada.
function adam.take(inv, id, n)
  n = whole(n or 1, 1, "a quantidade")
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
  if better ~= "max" and better ~= "min" then error("adam.record: use max ou min") end
  s.persist = s.persist or {}
  local old = s.persist[key]
  if old ~= nil and ((better == "max" and value <= old) or (better == "min" and value >= old)) then
    return false
  end
  s.persist[key] = value
  return true
end

-- Passa from[index] (o último, se omitido) para o fim de to e o devolve.
function adam.move(from, to, index)
  index = index or #from
  if not from[index] then return nil end
  local card = table.remove(from, index)
  to[#to+1] = card
  return card
end

-- Compra n cartas do topo (fim da lista). Monte vazio recebe o descarte
-- embaralhado. Devolve quantas vieram.
function adam.deal(deck, hand, n, discard, stream)
  local dealt = 0
  for _ = 1, n do
    if #deck == 0 and discard and #discard > 0 then
      while #discard > 0 do adam.move(discard, deck) end
      adam.shuffle(deck, stream)
    end
    if not adam.move(deck, hand) then break end
    dealt = dealt + 1
  end
  return dealt
end

-- Ondas: waves = {{delay=60, gap=30, units={"a","a","b"}}, ...}. w = {} no
-- estado. Chame por step; devolve o tipo a criar agora ou nil. Com alive > 0 a
-- onda seguinte espera. w.wave é a onda atual e w.done o fim das emissões.
function adam.waves(w, waves, alive)
  if w.done then return nil end
  w.wave, w.next = w.wave or 1, w.next or 1
  local wave = waves[w.wave]
  if not wave then w.done = true return nil end
  if not wave.units or #wave.units == 0 then error("adam.waves: a onda " .. w.wave .. " não tem units") end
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
      else error("adam.target: modo desconhecido: " .. tostring(mode)) end
      if not score or value < score then best, score = e, value end
    end
  end
  return best
end
