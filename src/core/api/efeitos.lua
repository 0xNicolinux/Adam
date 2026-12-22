-- Separate serializable streams keep cosmetic randomness out of gameplay.
function adam.random(stream)
  local seed = whole(stream.seed or 1, 1, "random seed")
  if seed >= 2147483647 then error("random seed out of range") end
  stream.seed = (seed * 48271) % 2147483647
  return stream.seed / 2147483647
end

function adam.burst(fx, count, options)
  local o = options or {}
  local list = fx.particles or {}
  local capacity = whole(fx.capacity or 128, 1, "particle capacity")
  local added = math.max(0, math.min(whole(count,0,"count"), capacity-#list))
  local life = whole(o.life or 30, 1, "particle life")
  for i=1,added do
    local angle = (o.angle or 0) + (adam.random(fx)-0.5)*(o.spread or 2*math.pi)
    local speed = (o.speed or 90)*(1+(adam.random(fx)-0.5)*(o.variation or 0))
    list[#list+1] = {
      x=o.x or 0, y=o.y or 0, vx=speed*math.cos(angle), vy=speed*math.sin(angle),
      gravity=o.gravity or 0, life=life, size=o.size or 2, color=o.color or 0xffffff
    }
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
      p.x, p.y = p.x+p.vx/60, p.y+p.vy/60
      kept = kept+1
      list[kept] = p
    end
  end
  for i=#list,kept+1,-1 do list[i] = nil end
  fx.particles = kept > 0 and list or nil
  return kept
end


-- Fisher-Yates com a mesma semente serializável de adam.random.
function adam.shuffle(list, stream)
  for i = #list, 2, -1 do
    local j = math.floor(adam.random(stream) * i) + 1
    list[i], list[j] = list[j], list[i]
  end
  return list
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
