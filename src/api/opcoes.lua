-- Preferências do jogador, menu de opções pronto, vagas de save e ícones de controle.
-- Tudo mora em s.persist.settings e a engine obedece: sound e volumes (0 a 1), fullscreen,
-- shake, vibration, text (tamanho do texto), vsync, fps (0 = sem limite), meter (mostra a taxa),
-- video (veja adam.video) e keys = {acao={"Space","pad:a"}}.
function adam.settings(s)
  return s.persist and s.persist.settings or {}
end
local function own(s)
  s.persist = s.persist or {}
  s.persist.settings = s.persist.settings or {}
  return s.persist.settings
end

-- Predefinições do palco, da mais leve para a mais pesada. Alta é a imagem de referência, a das capturas.
local levels = {
  {"minima", "Mínima", {scale=0.5, shadows=0, clouds=1, water=0, foliage=0, textures=0, ao=false, aa=3, sharp=1, blur=false, bloom=false, rays=false, grain=false}},
  {"baixa", "Baixa", {scale=0.67, shadows=1, clouds=1, water=0, foliage=0, textures=1, ao=false, aa=3, sharp=1, blur=false, bloom=true, rays=false, grain=false}},
  {"media", "Média", {scale=0.83, shadows=1, clouds=2, water=1, foliage=1, textures=2, ao=true, aa=3, sharp=1, blur=true, bloom=true, rays=true, grain=true}},
  {"alta", "Alta", {scale=1, shadows=2, clouds=3, water=2, foliage=2, textures=2, ao=true, aa=3, sharp=1, blur=true, bloom=true, rays=true, grain=true}},
  {"ultra", "Ultra", {scale=1, shadows=3, clouds=4, water=2, foliage=2, textures=2, ao=true, aa=4, sharp=1, blur=true, bloom=true, rays=true, grain=true}},
}
-- v é s.persist.settings.video: {preset="auto" ou um dos nomes acima, e o que o jogador mudou à mão}.
-- Devolve todos os valores. auto é o nível a que a engine chegou neste computador (4 = Alta).
function adam.video(v, auto)
  v = v or {}
  local out = {}
  local base = levels[auto or 4]
  for _, l in ipairs(levels) do if l[1] == v.preset then base = l end end
  for k, normal in pairs(base[3]) do
    if type(v[k]) == type(normal) then out[k] = v[k] else out[k] = normal end
  end
  if type(v.aa) == "boolean" then out.aa = v.aa and 3 or 0 end -- saves de quando só havia ligado e desligado
  return out
end

-- Vibra o controle neste passo: força grave e aguda de 0 a 1, segundos.
function adam.rumble(s, low, high, seconds)
  s.rumble = {low=low or 0.5, high=high or low or 0.5, seconds=seconds or 0.2}
end

-- Vagas: guarda o estado inteiro. info aparece em s.persist.slots[vaga], para o menu.
function adam.save(s, slot, info) s.slot = {save=tostring(slot), info=info or {}} end
function adam.load(s, slot)
  if not (s.persist and s.persist.slots and s.persist.slots[tostring(slot)]) then return false end
  s.slot = {load=tostring(slot)}
  return true
end

local keyboard = {up="Up", down="Down", left="Left", right="Right", action="Space", secondary="E",
  boost="Left Shift", mode="M", start="Return", pause="P", restart="R"}
local pad = {up="dpup", down="dpdown", left="dpleft", right="dpright", action="a", secondary="b",
  boost="x", mode="y", start="start", pause="back", prev="leftshoulder", next="rightshoulder",
  zl="lefttrigger", zr="righttrigger", stickL="leftstick", stickR="rightstick"}
local short = {Up="↑", Down="↓", Left="←", Right="→", Space="Espaço", Return="Enter", ["Left Shift"]="Shift",
  ["Right Shift"]="Shift", ["Left Ctrl"]="Ctrl", ["Right Ctrl"]="Ctrl", Escape="Esc", Backspace="Apagar"}
local names = {
  xbox={a="A", b="B", x="X", y="Y", start="Menu", back="View", leftshoulder="LB", rightshoulder="RB",
    lefttrigger="LT", righttrigger="RT", leftstick="LS", rightstick="RS"},
  playstation={a="cross", b="circle", x="square", y="triangle", start="Options", back="Create", leftshoulder="L1",
    rightshoulder="R1", lefttrigger="L2", righttrigger="R2", leftstick="L3", rightstick="R3"},
  switch={a="B", b="A", x="Y", y="X", start="+", back="-", leftshoulder="L", rightshoulder="R",
    lefttrigger="ZL", righttrigger="ZR", leftstick="LS", rightstick="RS"},
  deck={a="A", b="B", x="X", y="Y", start="Menu", back="View", leftshoulder="L1", rightshoulder="R1",
    lefttrigger="L2", righttrigger="R2", leftstick="L3", rightstick="R3"},
}
local arrows = {dpup="↑", dpdown="↓", dpleft="←", dpright="→"}

-- Nome cru da tecla ou do botão de uma ação, no dispositivo em uso ou no pedido.
local function raw(s, action, device)
  local chosen = (adam.settings(s).keys or {})[action] or {}
  for _, k in ipairs(chosen) do
    if (k:sub(1, 4) == "pad:") == (device ~= nil) then return device and k:sub(5) or k end
  end
  if device then return pad[action] end
  return keyboard[action] or (s.bindings or {})[action]
end
local function label(s, action, device)
  local k = raw(s, action, device)
  if not k then return "?" end
  if not device then return short[k] or k end
  return arrows[k] or (names[device] or names.xbox)[k] or k
end
-- Texto do botão: "Espaço", "A", "L1". Em PlayStation os quatro da direita são desenhos.
function adam.key(s, action)
  local shapes = {cross="X", circle="O", square="□", triangle="△"}
  local l = label(s, action, s.device)
  return shapes[l] or l
end

local face = {a=0x5fbf5a, b=0xe05a50, x=0x4c8fe0, y=0xf0c040}
-- Só em draw.lua: a tecla ou o botão de uma ação, centrado em (x, y). Devolve a largura.
function adam.icon(s, action, x, y, size)
  size = size or 32
  local device, code = s.device, raw(s, action, s.device)
  local l = label(s, action, device)
  if device and face[code] then
    circle(x, y, size/2, 0x20242c)
    if device == "playstation" then
      local r, t = size*0.22, math.max(2, size*0.08)
      if l == "cross" then
        line(x-r, y-r, x+r, y+r, 0x8fb0f0, t) line(x-r, y+r, x+r, y-r, 0x8fb0f0, t)
      elseif l == "circle" then ring(x, y, r*1.1, 0xf08080, t)
      elseif l == "square" then outline({x-r,y-r, x+r,y-r, x+r,y+r, x-r,y+r}, 0xe090d0, t)
      else outline({x,y-r*1.15, x+r*1.1,y+r*0.8, x-r*1.1,y+r*0.8}, 0x60d0b0, t) end
    else
      text(x, y, l, device == "switch" and 0xffffff or face[code], {size=size*0.6, font="bold", align="center", valign="middle"})
    end
    return size
  end
  local style = {size=size*0.5, font="bold", align="center", valign="middle"}
  local w = math.max(size, measure(l, style) + size*0.5)
  round_box(x - w/2, y - size/2, w, size, size*0.22, 0x9aa0ac)
  round_box(x - w/2 + 1, y - size/2 + 1, w - 2, size - size*0.12 - 1, size*0.2, 0xf2f3f6)
  text(x, y - size*0.05, l, 0x20242c, style)
  return w
end

-- Menu de opções. Abra com s.options = {} e chame a cada passo; devolve true enquanto aberto.
-- o = {music={"music"}, effects={"sfx"}, actions={{id="action", name="Pular"}, ...}, x, y, w, h}.
local sizes = {{1, "Normal"}, {1.15, "Grande"}, {1.3, "Muito grande"}}
local function volume(s, groups)
  return (adam.settings(s).volumes or {})[groups[1]] or 1
end
local function percent(v) return math.floor(v*100 + 0.5) .. "%" end
local function yes(v) return v and "Sim" or "Não" end

local rates = {0, 24, 30, 40, 45, 60, 75, 90, 100, 120, 144, 165, 180, 200, 240, 300, 360}
-- Cada ajuste do palco: campo, nome, valores e o que ele faz.
local details = {
  {"scale", "Resolução interna", {{0.4, "40%"}, {0.5, "50%"}, {0.67, "67%"}, {0.75, "75%"}, {0.83, "83%"}, {1, "100%"}, {1.25, "125%"}, {1.5, "150%"}, {2, "200%"}},
    "O tamanho em que a cena é calculada. É o ajuste que mais pesa. Acima de 100% a imagem fica mais lisa."},
  {"shadows", "Sombras", {{0, "Desligadas"}, {1, "Simples"}, {2, "Altas"}, {3, "Ultra"}}, "Nitidez e suavidade das sombras do sol."},
  {"clouds", "Nuvens", {{1, "Simples"}, {2, "Médias"}, {3, "Altas"}, {4, "Ultra"}}, "Quanto detalhe têm as nuvens e os redemoinhos."},
  {"water", "Reflexo na água", {{0, "Só o céu"}, {1, "Simples"}, {2, "Completo"}}, "O que aparece refletido na água."},
  {"foliage", "Vegetação", {{0, "Pouca"}, {1, "Média"}, {2, "Densa"}}, "Quantidade de capim e plantas pequenas. As árvores ficam."},
  {"textures", "Texturas", {{0, "Baixas"}, {1, "Médias"}, {2, "Altas"}}, "Baixas ocupam bem menos memória de vídeo. Não mudam a velocidade se ela já for suficiente."},
  {"ao", "Sombra de contato", nil, "Escurece os cantos e o encontro das coisas com o chão."},
  {"aa", "Antisserrilhado", {{0, "Desligado"}, {1, "Rápido"}, {2, "SMAA"}, {3, "Temporal"}, {4, "Temporal + SMAA"}},
    "Rápido e SMAA limpam a borda de cada quadro, sem rastro. Temporal junta os quadros vizinhos, tira o chiado e, abaixo de 100% de resolução, devolve o detalhe. Com SMAA, limpa ainda o que acaba de aparecer."},
  {"sharp", "Nitidez", {{0, "Suave"}, {1, "Normal"}, {2, "Forte"}}, "Realça o contorno depois de suavizar. Forte ajuda se a imagem parecer embaçada."},
  {"blur", "Desfoque de movimento", nil, "Borra o que passa depressa, como numa câmera."},
  {"bloom", "Brilho", nil, "Um halo em volta das luzes fortes."},
  {"rays", "Raios de sol", nil, "Feixes de luz quando o sol aparece."},
  {"grain", "Grão de filme", nil, "Um grão leve, que disfarça as faixas no céu."},
}
local notes = {
  vsync="Mostra cada quadro no compasso do monitor, sem cortes na imagem. Desligado, responde um pouco mais rápido.",
  fps="Segura os quadros por segundo. Ajuda a esfriar o computador e a poupar bateria.",
  meter="Mostra no canto quantos quadros por segundo o jogo está fazendo.",
  preset="Ajusta tudo de uma vez. Em Automática, o jogo começa em Alta e baixa sozinho se este computador não acompanhar. Trocar e voltar para ela refaz a medida.",
  details="Cada ajuste gráfico, um por um.",
}
for _, d in ipairs(details) do notes[d[1]] = d[4] end
local function custom(v) for _, d in ipairs(details) do if v[d[1]] ~= nil then return true end end return false end
local function find(list, value) for i, x in ipairs(list) do if (type(x) == "table" and x[1] or x) == value then return i end end end

-- O que faz a opção em foco, nas páginas de tela e de gráficos; nil nas outras.
function adam.options_note(s)
  local m = s.options
  if m and (m.page == "screen" or m.page == "video") then return notes[m.focus] or "" end
end

local function rows(s, o)
  local set = adam.settings(s)
  local list = {}
  local function add(id, name, value, amount) list[#list+1] = {id=id, name=name, value=value, amount=amount} end
  if s.options.page == "keys" then
    for _, a in ipairs(o.actions or {}) do
      add("key:" .. a.id, a.name, s.options.wait == a.id and "aperte…" or label(s, a.id, s.device))
    end
    add("reset", "Voltar ao padrão")
    add("back", "Voltar")
  elseif s.options.page == "screen" then
    add("vsync", "Sincronia vertical", yes(set.vsync ~= false))
    local fps = set.fps or 0
    add("fps", "Limite de quadros", fps == 0 and "Sem limite" or string.format("%d por segundo", fps))
    add("meter", "Mostrar a taxa de quadros", yes(set.meter))
    if (s.screen or {}).stage then
      local v = set.video or {}
      local name = adam.auto_level and "Automática: " .. levels[adam.auto_level()][2] or "Automática"
      for _, l in ipairs(levels) do if l[1] == v.preset then name = l[2] end end
      add("preset", "Predefinição gráfica", custom(v) and "Personalizada" or name)
      add("details", "Ajustar os gráficos")
    end
    add("back", "Voltar")
  elseif s.options.page == "video" then
    local v = set.video or {}
    local auto = (v.preset or "auto") == "auto"
    local now = adam.video(v, auto and adam.auto_level and adam.auto_level() or nil)
    for _, d in ipairs(details) do
      local k, value = d[1]
      if d[3] then value = (d[3][find(d[3], now[k])] or {nil, tostring(now[k])})[2]
      else value = yes(now[k]) end
      if auto and v[k] == nil then value = value .. " (auto)" end
      add(k, d[2], value)
    end
    add("back", "Voltar")
  else
    add("sound", "Volume geral", percent(set.sound or 1), set.sound or 1)
    for _, v in ipairs({{"music", "Música"}, {"effects", "Efeitos"}}) do
      local groups = o[v[1]] or {v[1] == "music" and "music" or "sfx"}
      add(v[1], v[2], percent(volume(s, groups)), volume(s, groups))
    end
    add("fullscreen", "Tela cheia", yes(set.fullscreen))
    add("shake", "Tremor da tela", yes(set.shake ~= false))
    add("vibration", "Vibração", yes(set.vibration ~= false))
    local size = sizes[1]
    for _, v in ipairs(sizes) do if v[1] == (set.text or 1) then size = v end end
    add("text", "Tamanho do texto", size[2])
    add("screen", "Tela e desempenho")
    if o.actions and #o.actions > 0 then add("keys", "Controles") end
    add("back", "Voltar")
  end
  local screen = s.screen or {}
  local sw, sh = screen.w or 960, screen.h or 540
  local w, h = o.w or sw*0.6, o.h or sh*0.8
  local x, y = o.x or (sw - w)/2, o.y or (sh - h)/2
  local step = math.min(h/#list, sh*0.1)
  for i, r in ipairs(list) do r.x, r.y, r.w, r.h = x, y + (h - step*#list)/2 + (i-1)*step, w, step*0.88 end
  return list
end

local function rebind(s, o, action, new)
  local keys = own(s).keys or {}
  own(s).keys = keys
  local gamepad = new:sub(1, 4) == "pad:"
  local device = gamepad and (s.device or "xbox") or nil
  local function put(id, k)
    local list = {}
    for _, old in ipairs(keys[id] or {}) do
      if (old:sub(1, 4) == "pad:") ~= gamepad then list[#list+1] = old end
    end
    list[#list+1] = k
    keys[id] = list
  end
  local before = raw(s, action, device)
  local bare = gamepad and new:sub(5) or new
  for _, a in ipairs(o.actions) do -- quem usava a tecla fica com a antiga
    if a.id ~= action and raw(s, a.id, device) == bare and before then
      put(a.id, gamepad and "pad:" .. before or before)
    end
  end
  put(action, new)
end

function adam.options(s, tap, input, o)
  o = o or {}
  local m = s.options
  if not m then return false end
  if m.wait then
    local new = input.pressed
    if new == "Escape" then m.wait = nil
    elseif new and new ~= "" then rebind(s, o, m.wait, new) m.wait = nil end
    return true
  end
  local list = rows(s, o)
  local quiet = {}
  for k, v in pairs(tap) do if k ~= "left" and k ~= "right" then quiet[k] = v end end
  local act = adam.menu(m, list, quiet, input)
  local id = act or m.focus
  local by = (tap.right and 1 or 0) - (tap.left and 1 or 0)
  if tap.pause or tap.secondary then act, id = "back", "back" end
  if not act and by == 0 then return true end
  local set = own(s)
  if id == "sound" or id == "music" or id == "effects" then
    local groups = o[id] or {id == "music" and "music" or "sfx"}
    local v = id == "sound" and (set.sound or 1) or volume(s, groups)
    v = v + (by ~= 0 and by or 1)*0.1
    v = math.floor(v*10 + 0.5)/10
    if v > 1 then v = by ~= 0 and 1 or 0 end
    v = math.max(0, v)
    if id == "sound" then set.sound = v else
      set.volumes = set.volumes or {}
      for _, g in ipairs(groups) do set.volumes[g] = v end
    end
  elseif id == "fullscreen" then set.fullscreen = not set.fullscreen
  elseif id == "shake" or id == "vibration" then set[id] = set[id] == false
  elseif id == "text" then
    local at = 1
    for i, v in ipairs(sizes) do if v[1] == (set.text or 1) then at = i end end
    set.text = sizes[(at - 1 + (by ~= 0 and by or 1)) % #sizes + 1][1]
  elseif id == "vsync" then set.vsync = set.vsync == false
  elseif id == "meter" then set.meter = not set.meter
  elseif id == "fps" then
    set.fps = rates[((find(rates, set.fps or 0) or 1) - 1 + (by ~= 0 and by or 1)) % #rates + 1]
  elseif id == "preset" then -- escolher uma predefinição desfaz o que foi mudado à mão
    local v = set.video or {}
    local at = 0
    for i, l in ipairs(levels) do if l[1] == v.preset then at = i end end
    if not custom(v) then at = (at + (by ~= 0 and by or 1)) % (#levels + 1) end
    set.video = {preset=at == 0 and "auto" or levels[at][1]}
  elseif m.page == "video" and notes[id] then
    set.video = set.video or {}
    local v, d = set.video, details[find(details, id)]
    local now = adam.video(v)[id]
    if d[3] then v[id] = d[3][((find(d[3], now) or 1) - 1 + (by ~= 0 and by or 1)) % #d[3] + 1][1] else v[id] = not now end
  elseif act == "keys" or act == "screen" then m.page, m.focus = act, nil
  elseif act == "details" then m.page, m.focus = "video", nil
  elseif act == "reset" then set.keys = nil
  elseif act == "back" then
    if m.page == "video" then m.page, m.focus = "screen", "details"
    elseif m.page then m.page, m.focus = nil, m.page else s.options = nil return false end
  elseif act then m.wait = act:sub(5) end
  return true
end

-- Só em draw.lua. style = {ink=, dim=, focus=, bar=}; o jogo desenha o fundo.
function adam.draw_options(s, o, style)
  if not s.options then return end
  local c = style or {}
  for _, r in ipairs(rows(s, o or {})) do
    local on = s.options.focus == r.id
    local size, middle = r.h*0.5/math.max(1, (adam.settings(s).text or 1)*0.9), r.y + r.h/2
    if on then round_box(r.x, r.y, r.w, r.h, r.h*0.25, c.focus or 0xffd080, 0.95) end
    local ink = on and (c.on or 0x181c24) or c.ink or 0xf0f0f0
    text(r.x + r.h*0.4, middle, r.name, ink, {size=size, font=c.font, valign="middle"})
    if r.amount then
      local x, w = r.x + r.w*0.55, r.w*0.27
      round_box(x, middle - r.h*0.08, w, r.h*0.16, r.h*0.08, on and 0x907040 or c.dim or 0x505868)
      if r.amount > 0 then round_box(x, middle - r.h*0.08, math.max(r.h*0.16, w*r.amount), r.h*0.16, r.h*0.08, ink) end
    end
    if r.value then
      local id = r.id:match("^key:(.*)")
      if id and s.options.wait ~= id then adam.icon(s, id, r.x + r.w - r.h, middle, r.h*0.72)
      else text(r.x + r.w - r.h*0.4, middle, r.value, ink, {size=size, font=c.font, valign="middle", align="right"}) end
    end
  end
end
