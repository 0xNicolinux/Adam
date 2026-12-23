-- Quinta Marcha: telas e painel.
local P = require("pista")
local M = require("mundo")
local W, H = 480, 270
local floor, sin = math.floor, math.sin
local clamp = adam.clamp
local TINTA, CLARO, OURO, CINZA = 0x140a20, 0xf6f0e4, 0xffc83c, 0xa89cb8
local VERM, CIANO, VERDE = 0xff4a5c, 0x58d8f0, 0x7ae05a
local PASSA = 5

-- A fonte não tem "º": ele vira um "o" pequeno no alto.
local escrita = text
local function text(x, y, t, cor, o)
  t = tostring(t)
  if not t:find("º", 1, true) then return escrita(x, y, t, cor, o) end
  local total, partes = 0, {}
  local tam = o.size
  local menor = {size=tam >= 32 and tam//32*16 or 16, font=o.font}
  local solto = {size=tam, font=o.font}
  while #t > 0 do
    local i = t:find("º", 1, true)
    local a = i and t:sub(1, i - 1) or t
    if #a > 0 then partes[#partes + 1] = {a, solto, 0}; total = total + measure(a, solto) end
    if i then
      partes[#partes + 1] = {"o", menor, tam >= 32 and 0 or -3}; total = total + measure("o", menor)
      t = t:sub(i + 2)
    else t = "" end
  end
  if o.align == "center" then x = x - total//2 elseif o.align == "right" then x = x - total end
  for _, p in ipairs(partes) do escrita(x, y + p[3], p[1], cor, p[2]); x = x + measure(p[1], p[2]) end
end

local function seta(x, y, dir, cor)
  polygon({x - dir*5, y - 7, x + dir*6, y, x - dir*5, y + 7}, TINTA); polygon({x - dir*3, y - 4, x + dir*4, y, x - dir*3, y + 4}, cor or CLARO)
end

-- Texto com contorno escuro, legível sobre qualquer cena.
local function escrever(x, y, t, cor, tam, al, fonte)
  tam = tam or 16
  local o = {size=tam, font=fonte or (tam == 8 and "mini.ttf" or "negrito.ttf"), align=al or "left"}
  local e = tam >= 32 and 2 or 1
  for _, d in ipairs({{-e, 0}, {e, 0}, {0, -e}, {0, e}, {e, e}, {0, e + 1}}) do text(x + d[1], y + d[2], t, TINTA, o) end
  text(x, y, t, cor, o)
end

local function painel(x, y, w, h, alfa)
  box(x, y, w, h, TINTA, alfa or .82)
  box(x, y, w, 1, 0x7a5a9a); box(x, y + h - 1, w, 1, 0x3a2450)
  box(x, y, 1, h, 0x7a5a9a); box(x + w - 1, y, 1, h, 0x3a2450)
end

local function xadrez(x, y, w, h, l, passo)
  for i = 0, w//l do
    for j = 0, h//l - 1 do
      if (i + j + (passo or 0)) % 2 == 0 then box(x + i*l, y + j*l, math.min(l, x + w - x - i*l), l, CLARO) else box(x + i*l, y + j*l, math.min(l, w - i*l), l, TINTA) end
    end
  end
end

local function rodape(t)
  box(0, 256, W, 14, TINTA, .88)
  text(W/2, 259, t, CINZA, {size=8, font="mini.ttf", align="center"})
end

local function escurecer(a) box(0, 0, W, H, TINTA, a) end

-- Letras cromadas: a mesma palavra desenhada em faixas de cor.
local function cromado(cx, y, t, tam)
  local o = {size=tam, font="negrito.ttf", align="center"}
  for d = 5, 1, -1 do text(cx + d, y + d, t, d == 5 and TINTA or 0x7a1838, o) end
  for _, d in ipairs({{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-2, -2}, {2, 2}}) do text(cx + d[1], y + d[2], t, TINTA, o) end
  local faixas = {{.18, 0xfff6d8}, {.34, 0xffe08a}, {.48, 0xffb03c}, {.54, 0x8a2a48}, {.66, 0xe8485a}, {.8, 0xff8a5a}, {1.1, 0xffd08a}}
  local ant = 0
  for _, f in ipairs(faixas) do
    local a, b = floor(y + ant*tam), floor(y + f[1]*tam)
    clip(0, a, W, b - a, function() text(cx, y, t, f[2], o) end)
    ant = f[1]
  end
end

local function mapa(p, x, y, l, cor)
  local pts = {}
  for _, q in ipairs(p.mapa) do pts[#pts + 1] = x + q[1]*l; pts[#pts + 1] = y + q[2]*l end
  outline(pts, TINTA, 7)
  outline(pts, cor or CLARO, 3)
  local a = p.mapa[1]
  box(x + a[1]*l - 5, y + a[2]*l - 1, 11, 3, VERM)
  return function(z)
    local f = (z % p.volta)/p.volta*#p.mapa
    local i = floor(f)
    local a, b = p.mapa[i % #p.mapa + 1], p.mapa[(i + 1) % #p.mapa + 1]
    return x + (a[1] + (b[1] - a[1])*(f - i))*l, y + (a[2] + (b[2] - a[2])*(f - i))*l
  end
end

local function passeio(s, p)
  local z = s.frame*.75 + 400
  local c = P.curvaEm(p, z)
  M.cena(p, {z=z, u=0, ceu=sin(s.frame*.002)*60, quadro=s.frame})
end

local function opcoes(lista, foco, y)
  for i, t in ipairs(lista) do
    local sim = i == foco
    if sim then
      local w = measure(t, {size=16, font="negrito.ttf"}) + 28
      box(W/2 - w/2, y - 2, w, 19, VERM)
      box(W/2 - w/2, y + 15, w, 2, 0x9a2038)
    end
    escrever(W/2, y, t, sim and CLARO or CINZA, 16, "center")
    y = y + 22
  end
end

local telas = {}

function telas.titulo(s)
  passeio(s, P.lista[2])
  box(0, 0, W, 120, {from=TINTA, to=0x5a1840, angle=90}, .35)
  cromado(W/2, 26, "QUINTA MARCHA", 64)
  local salvo = s.persist.camp
  opcoes(salvo and {"Continuar", "Novo campeonato"} or {"Novo campeonato"}, s.foco or 1, 142)
  if s.persist.campeonato then
    escrever(W/2, 200, "Melhor campeonato: " .. s.persist.campeonato .. " pontos", OURO, 16, "center")
  end
  rodape("SETAS DIRIGEM    ESPAÇO USA O NITRO    ENTER CONFIRMA    P PAUSA")
end

local function barra(x, y, nome, v, cor)
  escrever(x, y, nome, CLARO, 16)
  for i = 0, 9 do box(x + 84 + i*8, y + 4, 6, 8, i < v and cor or 0x3a2a4c) end
end

function telas.carro(s)
  backdrop("oficina", function()
    gradient(0, 0, W, 150, 0x2a1a44, 0x4a2a5c, 90)
    for i = 0, 7 do box(i*64 - 2, 0, 3, 150, 0x1c1030) end
    for i = 0, 3 do
      box(18 + i*62, 62, 44, 36, 0x1c1030); box(20 + i*62, 64, 40, 32, i % 2 == 0 and 0xe86a5a or 0xf0a050)
      box(20 + i*62, 82, 40, 14, 0x8a2a58)
    end
    box(0, 146, W, 4, 0x1c1030)
    -- piso xadrez em perspectiva
    for l = 0, 11 do
      local a, b = 150 + 120*(l/12)^1.5, 150 + 120*((l + 1)/12)^1.5
      for k = -9, 18 do
        local ea, eb = .35 + .65*(a - 150)/120, .35 + .65*(b - 150)/120
        polygon({150 + k*52*ea, a, 150 + (k + 1)*52*ea, a, 150 + (k + 1)*52*eb, b, 150 + k*52*eb, b}, (k + l) % 2 == 0 and 0x6a5478 or 0x34244a)
      end
    end
    local e = {}
    for i = 0, 35 do e[#e + 1] = 145 + 112*math.cos(i*math.pi/18); e[#e + 1] = 206 + 27*sin(i*math.pi/18) end
    local f = {}
    for i = 1, #e, 2 do f[i], f[i + 1] = e[i], e[i + 1] + 8 end
    polygon(f, 0x1c1030); polygon(e, 0x8a86a4); outline(e, 0xd8d4e8, 2)
  end)
  local m = P.carros[s.foco or 1]
  local q = s.t//7 % 16
  polygon({70, 208, 100, 196, 190, 196, 222, 208, 190, 221, 100, 221}, TINTA, .45)
  image(m.id .. "_giro", 57, 132, 176, 96, {src={q % 8*176, q//8*96, 176, 96}})
  escrever(16, 8, "Escolha seu carro", CLARO, 32)
  painel(282, 48, 186, 166)
  escrever(294, 52, m.nome, OURO, 32)
  text(294, 87, m.frase, CLARO, {size=16, font="texto.ttf"})
  barra(294, 110, "Velocidade", clamp(floor((m.vmax - 74)*.72 + .5), 1, 10), VERM)
  barra(294, 128, "Arranque", clamp(floor((m.acel - 10)*1.1 + .5), 1, 10), OURO)
  barra(294, 146, "Curva", clamp(floor((m.ader - .84)*33 + .5), 1, 10), CIANO)
  barra(294, 164, "Economia", clamp(floor((1.36 - m.gasto)*16 + .5), 1, 10), VERDE)
  barra(294, 182, "Nitro", m.nitro and 9 or 6, 0x7a9aff)
  for i = 1, 4 do
    local x = 327 + (i - 1)*28
    box(x, 224, 20, 12, i == (s.foco or 1) and CLARO or TINTA)
    box(x + 2, 226, 16, 8, P.carros[i].cor)
  end
  seta(308, 230, -1); seta(454, 230, 1)
  rodape("ESQUERDA E DIREITA TROCAM    ENTER ESCOLHE    E VOLTA")
end

function telas.pista(s)
  local p = P.lista[s.pista]
  passeio(s, p)
  escurecer(.35)
  local k = adam.tween(-300, 0, s.t, 24, "out")
  painel(16 + k, 18, 290, 226)
  escrever(28 + k, 22, "Etapa " .. s.pista .. " de " .. #P.lista, OURO, 16)
  escrever(28 + k, 38, p.nome, CLARO, 32)
  local y = 82
  local function linha(a, b, cor) escrever(28 + k, y, a, CINZA, 16); escrever(294 + k, y, b, cor or CLARO, 16, "right"); y = y + 19 end
  linha("Tempo", p.clima, p.aderencia < 1 and CIANO)
  linha("Voltas", tostring(p.voltas))
  linha("Extensão", (string.format("%.1f km", p.volta/1000):gsub("%.", ",")))
  linha("Melhor volta", P.tempo(s.persist["volta_" .. p.id]), OURO)
  linha("Melhor corrida", P.tempo(s.persist["corrida_" .. p.id]), OURO)
  y = y + 6
  escrever(28 + k, y, "Chegue até o " .. PASSA .. "º lugar para avançar", CLARO, 16)
  y = y + 20
  local gasto = P.carros[s.camp.carro].gasto*40*p.voltas
  escrever(28 + k, y, gasto > 100 and "O tanque não dura: pare no box" or "O tanque dura a corrida toda", gasto > 100 and VERM or VERDE, 16)
  mapa(p, 324 - k, 56, 134)
  rodape("ENTER VAI PARA A LARGADA    E SAI")
end

local function ponteiro(s, c, m)
  -- velocímetro
  local kmh = floor(c.v*3.6 + .5)
  painel(8, 222, 124, 41, .7)
  escrever(70, 224, tostring(kmh), CLARO, 32, "right")
  escrever(76, 236, "km/h", CINZA, 16)
  local n = clamp(floor(c.v/(m.vmax + 22)*22 + .5), 0, 22)
  for i = 0, 21 do box(14 + i*5, 255, 4, 4, i < n and (i > 17 and CIANO or i > 13 and VERM or i > 8 and OURO or VERDE) or 0x3a2a4c) end
end

local function hud(s)
  local p, r, c = P.lista[s.pista], s.corrida, s.carros[1]
  local m = P.carros[c.modelo]
  local pos
  for i, o in ipairs(P.ordem(s)) do if o.n == 1 then pos = i end end
  escrever(10, 2, pos .. "º", pos <= PASSA and OURO or CLARO, 48)
  escrever(pos > 9 and 74 or 50, 26, "de " .. #s.carros, CLARO, 16)
  escrever(W/2, 4, P.tempo(r.t), CLARO, 16, "center")
  if r.melhor then escrever(W/2, 20, "melhor " .. P.tempo(r.melhor), OURO, 16, "center") end
  escrever(470, 2, "Volta " .. math.min(r.volta, p.voltas) .. "/" .. p.voltas, CLARO, 32, "right")
  ponteiro(s, c, m)
  -- tanque e nitro
  painel(356, 222, 116, 41, .7)
  local baixo = c.comb < 25
  local pisca = baixo and s.t//12 % 2 == 0
  escrever(362, 224, "Tanque", pisca and VERM or CLARO, 16)
  box(412, 229, 54, 9, 0x3a2a4c)
  box(412, 229, 54*c.comb/100, 9, baixo and VERM or c.comb < 50 and OURO or VERDE)
  escrever(362, 243, "Nitro", CLARO, 16)
  for i = 1, 3 do
    local x = 412 + (i - 1)*18
    box(x, 246, 15, 11, TINTA); box(x + 1, 247, 13, 9, i <= c.nitros and CIANO or 0x3a2a4c)
    if i <= c.nitros then box(x + 1, 247, 13, 3, 0xc8f8ff) end
  end
  -- mapa pequeno
  local onde = mapa(p, 408, 44, 56, 0xd8d0e4)
  for i = #s.carros, 1, -1 do
    local o = s.carros[i]
    local x, y = onde(o.z)
    if o.n == 1 then box(x - 3, y - 3, 7, 7, TINTA); box(x - 2, y - 2, 5, 5, OURO)
    else box(x - 1, y - 1, 3, 3, VERM) end
  end
  -- avisos
  local v = c.z % p.volta
  local falta = (r.total - c.z)/p.volta*40*m.gasto
  if P.noBox(p, c.z, c.u) then
    escrever(W/2, 60, c.comb >= 100 and "Tanque cheio" or c.comb >= falta and "Já dá para terminar" or "Reabastecendo", c.comb >= falta and VERDE or OURO, 32, "center")
  elseif c.comb <= 0 then escrever(W/2, 60, "Sem combustível", VERM, 32, "center")
  elseif c.comb < falta and c.comb < 75 and c.z > 0 and (v > p.volta - 420 or v < P.BOX2 - 80) then
    escrever(W/2, 60, "Box à direita", s.t//10 % 2 == 0 and OURO or CLARO, 32, "center"); seta(344 + s.t//10 % 2*4, 78, 1, OURO)
  elseif r.aviso and s.t - r.aviso < 150 then
    if r.volta == p.voltas then escrever(W/2, 56, "Última volta", CLARO, 32, "center") end
    escrever(W/2, 88, P.tempo(r.ultima) .. (r.novo == r.aviso and "  recorde!" or ""), r.novo == r.aviso and OURO or CLARO, 16, "center")
  end
end

local function corrida(s)
  local p, r, c = P.lista[s.pista], s.corrida, s.carros[1]
  M.cena(p, {z=c.z, u=c.u, ceu=r.ceu, carros=s.carros, jogador=c, quadro=s.pausa and s.t or s.frame, tremor=r.tremor})
  for _, f in ipairs(s.fx.particles or {}) do
    box(floor(f.x), floor(f.y), f.size, f.size, f.color, math.min(1, f.life/14))
  end
  if c.nitro then
    for i = 1, 16 do
      local a = i*2.4 + s.frame*.37
      local x, y = math.cos(a), sin(a)
      local d = 150 + (i*53 + s.frame*9) % 120
      line(240 + x*d, 120 + y*d*.7, 240 + x*(d + 34), 120 + y*(d + 34)*.7, 0xe8f8ff, 1, .5)
    end
  end
end

function telas.largada(s)
  corrida(s); hud(s)
  local acesas = (s.t >= 60 and 1 or 0) + (s.t >= 110 and 1 or 0) + (s.t >= 160 and 1 or 0)
  painel(192, 48, 96, 36, .95)
  for i = 1, 3 do
    local x = 210 + (i - 1)*30
    circle(x, 66, 11, 0x2c1a3c)
    circle(x, 66, 9, i <= acesas and VERM or 0x4a2438)
    if i <= acesas then box(x - 4, 60, 4, 3, 0xffc8c8) end
  end
end

function telas.corrida(s)
  corrida(s); hud(s)
  if s.t < 70 then
    painel(192, 48, 96, 36, .95)
    for i = 1, 3 do local x = 210 + (i - 1)*30; circle(x, 66, 11, 0x2c1a3c); circle(x, 66, 9, VERDE); box(x - 4, 60, 4, 3, CLARO) end
  end
end

function telas.chegada(s)
  corrida(s)
  local l = s.corrida.lugar
  local k = adam.tween(-90, 0, s.t, 20, "back")
  xadrez(0, 58 + k, W, 8, 8, s.t//10)
  box(0, 66 + k, W, 58, TINTA, .8)
  xadrez(0, 124 + k, W, 8, 8, s.t//10)
  cromado(W/2, 66 + k, l == 1 and "VITÓRIA!" or l .. "º LUGAR", 48)
end

local function linhas(lista, x, y, w, valor)
  for i, l in ipairs(lista) do
    local eu = l.n == 1
    if eu then box(x + 4, y, w - 8, 15, VERM, .85) elseif i % 2 == 0 then box(x + 4, y, w - 8, 15, 0x4a2a60, .5) end
    local cor = eu and CLARO or i <= PASSA and CLARO or CINZA
    text(x + 28, y, i .. "º", cor, {size=16, font="negrito.ttf", align="right"})
    text(x + 38, y, l.nome, cor, {size=16, font="negrito.ttf"})
    valor(l, y, cor)
    y = y + 15
  end
end

function telas.resultado(s)
  corrida(s); escurecer(.55)
  local r = s.corrida
  escrever(16, 4, P.lista[s.pista].nome, CLARO, 32)
  painel(16, 42, 278, 208)
  local t1 = r.ordem[1].fim
  text(286, 47, "tempo", CINZA, {size=8, font="mini.ttf", align="right"})
  linhas(r.ordem, 16, 60, 278, function(l, y, cor)
    if l.pontos > 0 then text(172, y, "+" .. l.pontos, l.n == 1 and CLARO or OURO, {size=16, font="negrito.ttf", align="right"}) end
    text(284, y, P.tempo(l.fim), cor, {size=16, font="texto.ttf", align="right"})
  end)
  painel(304, 42, 162, 208)
  cromado(385, 48, r.lugar .. "º", 64)
  escrever(385, 120, r.passou and "Classificado" or "Não classificou", r.passou and VERDE or VERM, 16, "center")
  escrever(385, 146, "Melhor volta", CINZA, 16, "center")
  escrever(385, 162, P.tempo(r.melhor), CLARO, 16, "center")
  if r.recorde then escrever(385, 180, "Recorde da pista!", OURO, 16, "center") end
  text(314, 206, r.passou and "Os pontos entram na tabela do campeonato." or "Só os cinco primeiros avançam. Tente de novo.", CLARO, {size=16, font="texto.ttf", width=146})
  rodape(r.passou and "ENTER MOSTRA O CAMPEONATO" or "ENTER REPETE A ETAPA")
end

function telas.tabela(s)
  corrida(s); escurecer(.6)
  local r = s.corrida
  escrever(16, 4, "Campeonato", CLARO, 32)
  painel(16, 42, 278, 208)
  linhas(r.tabela, 16, 56, 278, function(l, y, cor)
    text(284, y, l.pontos .. (l.pontos == 1 and " ponto" or " pontos"), cor, {size=16, font="negrito.ttf", align="right"})
  end)
  painel(304, 42, 162, 208)
  escrever(316, 48, "Suas etapas", OURO, 16)
  for i, p in ipairs(P.lista) do
    local l, y = s.camp.lugares[i], 72 + (i - 1)*40
    text(316, y, p.nome, l and CLARO or CINZA, {size=16, font="texto.ttf"})
    text(316, y + 15, l and l .. "º lugar, " .. P.pontos[l] .. " pontos" or i == #s.camp.lugares + 1 and "Próxima" or "—", l and OURO or CINZA, {size=16, font="negrito.ttf"})
  end
  rodape(s.camp.etapa > #P.lista and "ENTER VAI PARA A FESTA" or "ENTER VAI PARA A ETAPA SEGUINTE")
end

function telas.campeao(s)
  passeio(s, P.lista[2]); escurecer(.25)
  local r = s.corrida
  local m = P.carros[s.camp.carro]
  cromado(W/2, 8, r.final == 1 and "CAMPEÃO!" or r.final .. "º NO GERAL", 64)
  escrever(W/2, 80, s.camp.pontos[1] .. " pontos com o " .. m.nome .. (r.recorde_camp and ", seu melhor campeonato" or ""), CLARO, 16, "center")
  local alt = {58, 40, 28}
  for i, x in ipairs({W/2, W/2 - 128, W/2 + 128}) do
    local h, l = alt[i], r.tabela[i]
    box(x - 62, 250 - h, 124, h + 6, i == 1 and 0xc88a20 or i == 2 and 0x8a90a8 or 0x9a5a38)
    box(x - 62, 250 - h, 124, 4, i == 1 and 0xffe08a or i == 2 and 0xd8dcec or 0xd89068)
    escrever(x, 252 - h, tostring(i), CLARO, 32, "center")
    local mod = l.n == 1 and s.camp.carro or ((l.n - 1) + s.camp.carro) % 4 + 1
    local pele = l.n == 1 and 1 or (l.n - 1) % 2 + 2
    M.carro({modelo=mod, pele=pele}, x, 250 - h, 112, l.n == 1 and 6 or i == 2 and 9 or 3, H, 0)
    escrever(x, 166 - h, l.nome, l.n == 1 and OURO or CLARO, 16, "center")
  end
  for _, f in ipairs(s.fx.particles or {}) do box(floor(f.x), floor(f.y), 3, 3, f.color) end
  rodape("ENTER TERMINA")
end

function draw(s)
  telas[s.fase](s)
  if s.pausa then
    escurecer(.6)
    escrever(W/2, 70, "Pausa", CLARO, 48, "center")
    opcoes({"Continuar", "Recomeçar a corrida", "Sair para o título"}, s.foco or 1, 134)
  end
end
