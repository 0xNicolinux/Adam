-- Fases feitas no LDtk (assets/nome.ldtk): salas em coordenadas do mundo, passagem de uma para
-- outra, portas, pontos de retorno e mapa. O arquivo não muda, então fica fora do estado; em s
-- vai só o "lugar": sala atual, salas vistas e transição.
local kinds = {solid={}, oneway={oneway=true}, slope_up={slope=1}, slope_down={slope=-1}}
local worlds = {}

-- Junta células iguais em poucos retângulos: primeiro na fileira, depois para baixo.
local function merge(cells, cols, rows, value)
  local open, done = {}, {}
  for row = 0, rows - 1 do
    local now, col = {}, 0
    while col < cols do
      if cells[row*cols + col + 1] == value then
        local first = col
        while col + 1 < cols and cells[row*cols + col + 2] == value do col = col + 1 end
        local key = first .. ":" .. col
        local rect = open[key]
        if rect then rect.h = rect.h + 1 else
          rect = {x=first, y=row, w=col - first + 1, h=1}
          done[#done + 1] = rect
        end
        now[key] = rect
      end
      col = col + 1
    end
    open = now
  end
  return done
end

local function fields(list)
  local out = {}
  for _, f in ipairs(list or {}) do out[f.__identifier] = f.__value end
  return out
end

local function build(level, names, legend)
  local room = {id=level.identifier, x=level.worldX, y=level.worldY, w=level.pxWid, h=level.pxHei,
    color=tonumber((level.__bgColor or "#000000"):sub(2), 16), fields=fields(level.fieldInstances),
    walls={}, zones={}, things={}, layers={}}
  if not level.layerInstances then
    error("adam.world: desmarque \"Save levels separately\" nas opções do projeto no LDtk")
  end
  for n = #level.layerInstances, 1, -1 do -- no LDtk a primeira camada é a da frente
    local layer = level.layerInstances[n]
    local size, cols, rows = layer.__gridSize, layer.__cWid, layer.__cHei
    local ox, oy = room.x + (layer.__pxTotalOffsetX or 0), room.y + (layer.__pxTotalOffsetY or 0)
    for value, name in pairs(names[layer.layerDefUid] or {}) do
      local kind = legend[name]
      local list = room.walls
      if not kind then
        room.zones[name] = room.zones[name] or {}
        list = room.zones[name]
      end
      if #(layer.intGridCsv or {}) > 0 then
        for _, r in ipairs(merge(layer.intGridCsv, cols, rows, value)) do
          local across, down = 1, 1 -- cada rampa é uma peça de um bloco
          if kind and kind.slope then across, down = r.w, r.h end
          for i = 0, across - 1 do for j = 0, down - 1 do
            local w = {x=ox + (r.x + i)*size, y=oy + (r.y + j)*size, w=r.w*size/across, h=r.h*size/down}
            for k, v in pairs(kind or {}) do w[k] = v end
            list[#list + 1] = w
          end end
        end
      end
    end
    for _, e in ipairs(layer.entityInstances or {}) do
      local f, points = fields(e.fieldInstances), {}
      for _, field in ipairs(e.fieldInstances or {}) do
        if field.__type == "Point" and field.__value then
          points[field.__identifier] = {field.__value}
        elseif field.__type == "Array<Point>" then points[field.__identifier] = field.__value end
      end
      for name, list in pairs(points) do -- pontos em pixels do mundo, no meio da célula
        for i, p in ipairs(list) do
          list[i] = {x=ox + (p.cx + 0.5)*size, y=oy + (p.cy + 0.5)*size}
        end
        f[name] = list
      end
      local pivot = e.__pivot or {0, 0}
      room.things[#room.things + 1] = {id=e.iid, kind=e.__identifier, room=room.id, fields=f,
        x=ox + e.px[1] - e.width*pivot[1], y=oy + e.px[2] - e.height*pivot[2], w=e.width, h=e.height}
    end
    local tiles = #(layer.autoLayerTiles or {}) > 0 and layer.autoLayerTiles or layer.gridTiles or {}
    if #tiles > 0 and layer.visible ~= false then
      -- Fileira por fileira, para desenhar só o que está à vista.
      local out = {name=layer.__identifier, size=size, alpha=layer.__opacity, rows={},
        image=layer.__tilesetRelPath:match("[^/\\]+$"):gsub("%.%w+$", "")}
      for _, t in ipairs(tiles) do
        local row = t.px[2]//size
        out.rows[row] = out.rows[row] or {}
        table.insert(out.rows[row], {ox + t.px[1], oy + t.px[2], t.src[1], t.src[2], t.f or 0, t.a or 1})
      end
      out.oy = oy
      room.layers[#room.layers + 1] = out
    end
  end
  return room
end

function adam.world(name, legend)
  if worlds[name] then return worlds[name] end
  local raw = adam.data(name .. ".ldtk")
  if not raw.levels or not raw.defs then error("adam.world: " .. name .. ".ldtk não é um projeto do LDtk") end
  local names, list, where = {}, {}, {}
  for _, layer in ipairs(raw.defs.layers) do
    names[layer.uid] = {}
    for _, v in ipairs(layer.intGridValues or {}) do names[layer.uid][v.value] = v.identifier or tostring(v.value) end
  end
  local levels, line = {}, 0
  for _, level in ipairs(raw.levels) do
    if raw.worldLayout == "LinearHorizontal" then level.worldX, level.worldY, line = line, 0, line + level.pxWid
    elseif raw.worldLayout == "LinearVertical" then level.worldX, level.worldY, line = 0, line, line + level.pxHei end
    levels[level.identifier] = level
    list[#list + 1] = {id=level.identifier, x=level.worldX, y=level.worldY, w=level.pxWid, h=level.pxHei,
      depth=level.worldDepth or 0}
    for _, layer in ipairs(level.layerInstances or {}) do
      for _, e in ipairs(layer.entityInstances or {}) do where[e.iid] = level.identifier end
    end
  end
  -- Cada sala só é montada na primeira vez que alguém entra nela.
  local world = {list=list, where=where, rooms=setmetatable({}, {__index=function(rooms, id)
    if not levels[id] then return nil end
    rooms[id] = build(levels[id], names, legend or kinds)
    return rooms[id]
  end})}
  worlds[name] = world
  return world
end

-- Objetos de um tipo; sem sala, procura no mundo inteiro.
function adam.things(world, kind, room)
  local out = {}
  for _, r in ipairs(world.list) do
    if not room or r.id == room then
      for _, t in ipairs(world.rooms[r.id].things) do
        if t.kind == kind then out[#out + 1] = t end
      end
    end
  end
  return out
end

local function roomAt(world, x, y, depth)
  for _, r in ipairs(world.list) do
    if r.depth == depth and x >= r.x and x < r.x + r.w and y >= r.y and y < r.y + r.h then return r end
  end
end

local function put(hero, x, y)
  hero.x, hero.y = x, y
  if hero.body then hero.body.vx, hero.body.vy = 0, 0 end
end

local function enter(place, world, id, hero)
  place.room, place.seen = id, place.seen or {}
  place.seen[id] = true
  place.entry = {room=id, x=hero.x, y=hero.y}
end

-- Um passo de navegação. Devolve a sala e true enquanto a passagem acontece: não mova nada
-- nesses quadros. place = {} em s; opções: slide e fade (quadros), blend (câmera).
function adam.visit(place, world, hero, cam, options)
  local o = options or {}
  local slide, fade, blend = o.slide or 30, o.fade or 40, o.blend or 0.15
  local cx, cy = hero.x + hero.w/2, hero.y + hero.h/2
  if not place.room then
    local r = roomAt(world, cx, cy, 0)
    if not r then error("adam.visit: o herói não está em nenhuma sala") end
    enter(place, world, r.id, hero)
    adam.follow(cam, cx, cy, 1, r)
  end
  local room = world.rooms[place.room]

  if place.trip then -- porta ou volta: escurece, troca de lugar, clareia
    local trip = place.trip
    trip.t = trip.t + 1
    if trip.t == fade//2 then
      put(hero, trip.x, trip.y)
      enter(place, world, trip.room, hero)
      room = world.rooms[place.room]
      adam.follow(cam, hero.x + hero.w/2, hero.y + hero.h/2, 1, room)
    end
    place.cover = 1 - math.abs(2*trip.t/fade - 1)
    if trip.t >= fade then place.trip, place.cover = nil, nil end
    return room, true
  end

  local outside = cx < room.x or cx >= room.x + room.w or cy < room.y or cy >= room.y + room.h
  if outside and not place.slide then
    local depth
    for _, r in ipairs(world.list) do if r.id == place.room then depth = r.depth end end
    local r = roomAt(world, cx, cy, depth)
    place.lost = not r or nil -- saiu do mundo: caiu num buraco sem sala embaixo
    if r then
      enter(place, world, r.id, hero)
      room = world.rooms[r.id]
      place.slide = {t=0, x=cam.x, y=cam.y}
    end
  elseif not outside then place.lost = nil end

  if place.slide then
    local from = place.slide
    from.t = from.t + 1
    adam.follow(cam, cx, cy, 1, room)
    local t = math.min(1, from.t/slide)
    t = t*t*(3 - 2*t)
    cam.x, cam.y = from.x + (cam.x - from.x)*t, from.y + (cam.y - from.y)*t
    if from.t >= slide then place.slide = nil end
    return room, true
  end
  adam.follow(cam, cx, cy, blend, room)
  return room, false
end

-- Entra por uma porta: um objeto com um campo de referência a outro. O herói sai com os pés na
-- base do destino.
function adam.travel(place, world, hero, door, field)
  local ref = door.fields[field or "target"]
  local id = ref and world.where[ref.entityIid]
  if not id then error("adam.travel: a porta " .. door.id .. " não aponta para outro objeto") end
  for _, t in ipairs(world.rooms[id].things) do
    if t.id == ref.entityIid then
      place.trip = {t=0, room=id, x=t.x + (t.w - hero.w)/2, y=t.y + t.h - hero.h}
    end
  end
end

-- Ponto de retorno (banco, fogueira) e volta para ele. Com "entry", volta à entrada da sala.
function adam.rest(place, hero)
  place.home = {room=place.room, x=hero.x, y=hero.y}
end
function adam.back(place, entry)
  local to = not entry and place.home or place.entry
  place.trip = {t=0, room=to.room, x=to.x, y=to.y}
end

-- Para draw.lua, dentro de camera(cam): os blocos de uma sala que estão à vista. only escolhe
-- as camadas: {"Paredes"} ou uma função(nome).
function adam.draw_room(world, id, cam, only)
  local room = world.rooms[id]
  local w, h = screen()
  local z = cam.zoom or 1
  local x0, y0, x1, y1 = cam.x - w/2/z, cam.y - h/2/z, cam.x + w/2/z, cam.y + h/2/z
  local pick = only
  if type(only) == "table" then
    pick = function(name)
      for _, n in ipairs(only) do if n == name then return true end end
    end
  end
  for _, layer in ipairs(room.layers) do
    if not pick or pick(layer.name) then
      local size = layer.size
      for row = math.floor((y0 - layer.oy)/size) - 1, math.floor((y1 - layer.oy)/size) do
        for _, t in ipairs(layer.rows[row] or {}) do
          if t[1] < x1 and t[1] + size > x0 then
            local f = t[5]
            -- Virar na vertical é girar meia volta e espelhar.
            image(layer.image, t[1], t[2], size, size, {src={t[3], t[4], size, size}, alpha=layer.alpha*t[6],
              flip=(f == 1 or f == 2), angle=f >= 2 and 180 or 0})
          end
        end
      end
    end
  end
end

-- Mapa das salas vistas, centrado na atual, dentro do retângulo dado.
function adam.minimap(world, place, x, y, w, h, options)
  local o = options or {}
  local here = world.rooms[place.room]
  local scale = o.scale or 1/16
  local ox, oy = x + w/2 - (here.x + here.w/2)*scale, y + h/2 - (here.y + here.h/2)*scale
  clip(x, y, w, h, function()
    for _, r in ipairs(world.list) do
      if place.seen[r.id] then
        local now = r.id == place.room
        box(ox + r.x*scale, oy + r.y*scale, r.w*scale - 1, r.h*scale - 1,
          now and (o.now or 0xffd080) or o.color or 0x5070a0)
      end
    end
  end)
end
