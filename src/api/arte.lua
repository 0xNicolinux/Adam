-- Folhas de sprites no formato do Aseprite (JSON por matriz), feitas nele, por
-- tools/aseprite.py ou por tools/sprites3d.py. A folha é lida de assets/ e nunca vai para o
-- estado; e.anim guarda só o nome dela, a animação e o tempo.
local sheets = {}

local function rows(list)
  -- "json-hash" traz um objeto; aqui basta a ordem dos quadros
  if #list > 0 then return list end
  error("adam.sheet: exporte do Aseprite com o formato Array, não Hash")
end

function adam.sheet(name)
  if sheets[name] then return sheets[name] end
  local raw = adam.data(name)
  if not raw.frames or not raw.meta then error("adam.sheet: " .. name .. ".json não é uma folha do Aseprite") end
  local sheet = {image=name, frames={}, clips={}, slices={}, events={}}
  if raw.meta.image then sheet.image = raw.meta.image:match("[^/\\]+$") end
  for i, f in ipairs(rows(raw.frames)) do
    local inner = f.spriteSourceSize or {x=0, y=0}
    sheet.frames[i] = {x=f.frame.x, y=f.frame.y, w=f.frame.w, h=f.frame.h, dx=inner.x, dy=inner.y,
      ticks=math.max(1, math.floor((f.duration or 100) * 0.06 + 0.5))}
    if f.sourceSize then sheet.w, sheet.h = f.sourceSize.w, f.sourceSize.h end
  end
  sheet.w, sheet.h = sheet.w or sheet.frames[1].w, sheet.h or sheet.frames[1].h
  sheet.pivot = {x=sheet.w/2, y=sheet.h}
  local function clip(tag, from, to, direction, times)
    local order, length = {}, 0
    for i = from, to do order[#order + 1] = i end
    if direction == "reverse" or direction == "pingpong_reverse" then
      for i = 1, #order//2 do order[i], order[#order+1-i] = order[#order+1-i], order[i] end
    end
    if direction and direction:sub(1, 8) == "pingpong" then
      for i = #order - 1, 2, -1 do order[#order + 1] = order[i] end
    end
    for _, i in ipairs(order) do length = length + sheet.frames[i].ticks end
    sheet.clips[tag] = {order=order, length=length, once=times == 1 or nil}
  end
  for _, t in ipairs(raw.meta.frameTags or {}) do
    clip(t.name, t.from + 1, t.to + 1, t.direction, tonumber(t["repeat"] or 0))
  end
  if not next(sheet.clips) then clip("tudo", 1, #sheet.frames) end
  -- Fatias viram áreas: "golpe" vale do quadro em que aparece até a próxima chave.
  for _, s in ipairs(raw.meta.slices or {}) do
    local by, keys = {}, s.keys or {}
    for k, key in ipairs(keys) do
      for i = key.frame + 1, k < #keys and keys[k+1].frame or #sheet.frames do
        if key.bounds.w > 0 and key.bounds.h > 0 then by[i] = key.bounds end
      end
      if s.name == "pivot" and key.pivot and k == 1 then
        sheet.pivot = {x=key.bounds.x + key.pivot.x, y=key.bounds.y + key.pivot.y}
      end
    end
    sheet.slices[s.name] = by
  end
  -- Texto livre ("user data") de um cel vira evento daquele quadro.
  for _, layer in ipairs(raw.meta.layers or {}) do
    for _, cel in ipairs(layer.cels or {}) do
      if cel.data and cel.data ~= "" then sheet.events[cel.frame + 1] = cel.data end
    end
  end
  sheets[name] = sheet
  return sheet
end

local function current(anim)
  local sheet = adam.sheet(anim.sheet)
  local clip = sheet.clips[anim.clip]
  if not clip then error("a folha " .. anim.sheet .. " não tem a animação " .. tostring(anim.clip)) end
  local t = clip.once and math.min(anim.t, clip.length - 1) or anim.t % clip.length
  for n, i in ipairs(clip.order) do
    local ticks = sheet.frames[i].ticks
    if t < ticks then return i, t == 0, sheet, n end
    t = t - ticks
  end
end

-- Chame uma vez por passo com a animação que deveria tocar. options:
--   links = {["run>idle"]="freia", ["*>idle"]="para"}: passagem tocada uma vez antes
--   once  = true toca uma vez e para no último quadro; again = true recomeça
--   speed = velocidade (1 é a da folha)
-- Devolve {frame=, event=, done=}.
function adam.animate(e, sheet, name, options)
  local o, a = options or {}, e.anim
  local book = adam.sheet(sheet)
  if not book.clips[name] then error("a folha " .. sheet .. " não tem a animação " .. tostring(name)) end
  if not a or a.sheet ~= sheet then
    a = {sheet=sheet, clip=name, want=name, t=0, sx=1, sy=1}
    e.anim = a
  elseif a.want ~= name or o.again then
    local links = o.links or {}
    local link = links[a.want .. ">" .. name] or links["*>" .. name]
    a.clip, a.want, a.t, a.bridge = link or name, name, 0, link and true or nil
  else
    a.t = a.t + (o.speed or 1)
    if a.bridge and a.t >= book.clips[a.clip].length then a.clip, a.t, a.bridge = name, 0, nil end
  end
  a.once = o.once or nil
  -- O esticão volta sozinho ao normal.
  a.sx, a.sy = 1 + (a.sx - 1) * 0.82, 1 + (a.sy - 1) * 0.82
  if math.abs(a.sx - 1) < 0.005 then a.sx = 1 end
  if math.abs(a.sy - 1) < 0.005 then a.sy = 1 end
  local length = book.clips[a.clip].length
  local done = (a.once or book.clips[a.clip].once) and not a.bridge and a.t >= length - 1
  if a.once and a.t > length - 1 then a.t = length - 1 end
  local i, first = current(a)
  local event = i ~= a.last and book.events[i] or nil
  a.last = i
  return {frame=i, event=event, done=done, first=first}
end

-- Estica (sx < 1, sy > 1) ou achata, conservando mais ou menos o volume.
function adam.squash(e, sx, sy)
  if e.anim then e.anim.sx, e.anim.sy = sx, sy or 1/sx end
end

-- Área da fatia no quadro atual, relativa à entidade, para adam.area e adam.strike; nil se a
-- fatia não existe neste quadro. O pivô da folha fica no meio dos pés da entidade.
function adam.slice(e, name, scale)
  if not e.anim then return nil end
  local i, _, sheet = current(e.anim)
  local r = sheet.slices[name] and sheet.slices[name][i]
  if not r then return nil end
  scale = scale or 1
  return {x=e.w/2 + (r.x - sheet.pivot.x)*scale, y=e.h + (r.y - sheet.pivot.y)*scale, w=r.w*scale, h=r.h*scale}
end

-- Só no draw.lua: desenha a entidade no quadro atual. options: x, y (padrão e.x, e.y), scale,
-- flip (padrão: olhando para a esquerda), angle e as opções de image (alpha, tint, flash...).
function adam.sprite(e, options)
  if not image then error("adam.sprite só vale em draw.lua") end
  local o, a = options or {}, e.anim
  if not a then return end
  local i, _, sheet = current(a)
  local f, scale = sheet.frames[i], o.scale or 1
  local face = e.move and e.move.face or e.face or 1
  local flip = o.flip
  if flip == nil then flip = face < 0 end
  local w, h = scale * (a.sx or 1), scale * (a.sy or 1)
  local x = f.dx - sheet.pivot.x
  if flip then x = -x - f.w end
  local pass = {src={f.x, f.y, f.w, f.h}, flip=flip}
  for _, key in ipairs({"alpha", "tint", "filter", "flash", "flash_color"}) do pass[key] = o[key] end
  local fx, fy = (o.x or e.x) + e.w/2, (o.y or e.y) + e.h
  if o.angle and o.angle ~= 0 then
    transform(fx, fy, o.angle, 1, function()
      image(sheet.image, x*w, (f.dy - sheet.pivot.y)*h, f.w*w, f.h*h, pass)
    end)
  else image(sheet.image, fx + x*w, fy + (f.dy - sheet.pivot.y)*h, f.w*w, f.h*h, pass) end
end
