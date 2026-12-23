-- A estrada vista de trás do carro, desenhada linha por linha da tela como nos jogos de 16 bits:
-- cada linha tem uma profundidade, e dela saem a faixa de chão e a de asfalto na escala certa.
local P = require("pista")
local M = {LARG=480, ALT=270, F=300, HOR=104, ALTURA=3.33, ATRAS=7.1, LONGE=130}
local W, H, F, HOR, MEIA, TRECHO = M.LARG, M.ALT, M.F, M.HOR, P.MEIA, P.TRECHO
local floor, max, min = math.floor, math.max, math.min
local clamp = adam.clamp
local FUNDO = {dia={560, 576}, poente={540, 540}, chuva={540, 544}, noite={672, 768}}

local function brilho(fn) blend("add"); fn(); blend("normal") end

local function nivel(x, teto)
  local k = 0
  while x >= 2 and k < teto do x, k = x/2, k + 1 end
  return k
end

local function repetir(nome, larg, desloc, y)
  local x = -(desloc % larg)
  while x < W do image(nome, floor(x), y, larg, 200); x = x + larg end
end

-- Sprites com versões menores ao lado (1/2, 1/4, 1/8): usa a que tem o tamanho mais próximo.
local function objeto(nome, w0, h0, cx, base, w, corte, alfa)
  local k = nivel(w0/max(1, w), 3)
  local e = 2^k
  local h = w*h0/w0
  local topo = base - h
  local visivel = clamp((min(corte, H) - topo)/h, 0, 1)
  if visivel <= 0 or h < 1 then return end
  local x = k == 0 and 0 or w0*(2 - 2^(1 - k))
  image(nome, floor(cx - w/2 + .5), floor(topo + .5), max(1, floor(w + .5)), max(1, floor(h*visivel + .5)),
    {src={x, 0, w0/e, h0/e*visivel}, alpha=alfa})
end

local function placa(cx, base, h, dir, corte)
  if base > corte + 1 and base - h > corte then return end
  local l = h*.62
  local x, y = floor(cx - l/2), floor(base - h)
  local fim = min(corte, base)
  if fim > y + l then box(floor(cx - h*.05), y + l, max(1, h*.1), fim - y - l, 0x6a6a78) end
  local a = min(l, fim - y)
  if a < 1 then return end
  clip(x - 1, y - 1, l + 2, a + 1, function()
    box(x - 1, y - 1, l + 2, l + 2, 0x20141c)
    box(x, y, l, l, 0xf4c430)
    if l > 5 then
      local m, q = x + l/2, l*.28
      polygon({m + dir*q, y + l/2, m, y + l*.14, m - dir*q*.8, y + l*.14, m + dir*q*.2, y + l/2, m - dir*q*.8, y + l*.86, m, y + l*.86}, 0x20141c)
    end
  end)
end

local function garagem(cx, base, e, corte, n)
  -- e = pontos por metro; módulo do box com toldo listrado
  local w, h = 9*e, 4.6*e
  local y = base - h
  if y >= corte then return end
  clip(0, 0, W, max(0, min(H, corte)), function()
    box(cx, y, w, h, 0x3a3f52)
    box(cx, y, w, h*.22, n % 2 == 0 and 0xd8344a or 0xf0f0f4)
    box(cx, y + h*.22, w, max(1, h*.05), 0x1a1620)
    box(cx + w*.12, y + h*.42, w*.76, h*.58, 0x181522)
    if e > 6 then
      box(cx + w*.18, y + h*.5, w*.2, h*.12, 0xffe08a)
      box(cx + w*.62, y + h*.66, w*.18, h*.34, 0xc8482c)
    end
  end)
end

-- Os quadros dos carros foram renderizados com a câmera da estrada: 176x96, foco 300, eixo traseiro
-- a 7,1 m, tocando o chão em (88, 80). Um ponto do carro cai no mesmo lugar no sprite e aqui.
local QW, QH, QX, QY, PASSO = 176, 96, 88, 80, 3.5
local EIXOS = {vulto=2.48, raia=2.68, tatu=2.14, cometa=2.48}
M.RETO = 6

-- lado, altura e avanço em metros a partir do eixo traseiro; devolve o desvio no quadro.
local function ponto(col, lado, alt, avanco)
  local g = math.rad((col - M.RETO)*PASSO)
  local x = lado*math.cos(g) + avanco*math.sin(g)
  local d = M.ATRAS + avanco*math.cos(g) - lado*math.sin(g)
  return x*F/d, (M.ALTURA - alt)*F/d - M.ALTURA*F/M.ATRAS
end

-- balanco levanta só a carroceria: as rodas ficam no chão.
function M.carro(c, cx, base, w, coluna, corte, balanco)
  local k = w >= 90 and 0 or w >= 46 and 1 or w >= 23 and 2 or 3
  local e = 2^k
  local y0 = k == 0 and 0 or k == 1 and 192 or k == 2 and 288 or 336
  local fw, fh = QW/e, QH/e
  local q = w/128
  local lw, h = QW*q, QH*q
  local x, topo = floor(cx - QX*q + .5), floor(base - QY*q + .5)
  local vis = clamp((corte - topo)/h, 0, 1)
  if vis <= 0 then return end
  local modelo = P.carros[c.modelo].id .. c.pele
  local sy = y0 + (c.freio and fh or 0)
  lw = max(2, floor(lw + .5))
  image(modelo, x, topo, lw, max(1, floor(h*vis + .5)), {src={coluna*fw, sy, fw, fh*vis}})
  if (balanco or 0) > 0 and vis > .7 then
    image(modelo, x, topo - balanco, lw, floor(h*.66 + .5), {src={coluna*fw, sy, fw, fh*.66}})
  end
end

-- Sombra com a planta do carro, girada junto, e uma marca escura embaixo de cada roda.
local function sombra(c, cx, base, w, col)
  local q = w/128
  local function forma(pts, alfa)
    local lista = {}
    for _, p in ipairs(pts) do
      local x, y = ponto(col, p[1], 0, p[2])
      lista[#lista + 1] = cx + x*q; lista[#lista + 1] = base + y*q
    end
    polygon(lista, 0x0a0614, alfa)
  end
  local eixo = EIXOS[P.carros[c.modelo].id]
  local f = eixo + .75
  forma({{-1, -.75}, {-1.18, -.3}, {-1.18, f - .4}, {-.9, f}, {.9, f}, {1.18, f - .4}, {1.18, -.3}, {1, -.75}}, .5)
  if w > 40 then
    for _, a in ipairs({0, eixo}) do
      for lado = -1, 1, 2 do
        local l = lado*.88
        forma({{l - .26, a - .42}, {l - .26, a + .4}, {l + .26, a + .4}, {l + .26, a - .42}}, .55)
      end
    end
  end
end

-- v = {z, u, carros, jogador, ceu, quadro, tremor}: z e u são de quem a câmera segue.
function M.cena(p, v)
  local id, noite, chove = p.id, p.id == "noite", p.id == "chuva"
  local q = v.quadro
  local tr = v.tremor and floor(math.sin(q*2.3)*v.tremor*.5 + .5) or 0
  local camz = v.z - M.ATRAS
  local camx = v.u*MEIA*.82
  local camy = P.alturaEm(p, v.z) + M.ALTURA
  local hor = HOR + tr
  -- fundo
  local rumo = v.ceu or 0
  repetir("ceu_" .. id, FUNDO[id][1], rumo*1.1 + (chove and q*.12 or 0), hor - 150)
  box(0, hor + 40, W, H, p.nevoa)
  local y0 = P.alturaEm(p, v.z + 120) - P.alturaEm(p, v.z)
  repetir("serra_" .. id, FUNDO[id][2], rumo*2.6, floor(hor - 150 + clamp(-y0*.7, -9, 9)))

  -- projeção dos trechos, de perto para longe
  local base = floor(camz/TRECHO)
  local frac = camz/TRECHO - base
  local n = p.n
  -- Desvio lateral visto da câmera. Dentro do trecho a curva é constante, então a conta é contínua:
  -- ao trocar de trecho, a estrada não salta.
  local x, dx = 0, 0
  local MX = {[0]=0}
  local ymin = H
  local X, Y, S, Z, C = {}, {}, {}, {}, {}
  local alt, curva = p.alto, p.curva
  local chao, asfalto = "chao_" .. id, "pista_" .. id
  local nomesC, nomesP = {}, {}
  for k = 0, 7 do nomesC[k] = chao .. k; nomesP[k] = asfalto .. k end
  -- começa logo à frente da câmera
  local za = 3
  local fa = frac + za/TRECHO
  local pa = floor(fa)
  local function altura(t) local i = floor(t); local a, b = alt[(base + i) % n + 1], alt[(base + i + 1) % n + 1]; return a + (b - a)*(t - i) end
  local s1 = F/za
  local c0 = p.curva[base % n + 1]
  local x0
  if pa == 0 then x0 = c0*(za/TRECHO)^2/2
  else
    local r0, r1 = 1 - frac, fa - 1
    local c1 = p.curva[(base + 1) % n + 1]
    x, dx = c0*r0*r0/2, c0*r0
    MX[1] = x
    x0 = x + dx*r1 + c1*r1*r1/2
  end
  local x1, y1 = W/2 + (x0 - camx)*s1, hor + (camy - altura(fa))*s1
  local volta = p.volta
  for i = pa, M.LONGE do
    local zi = (i + 1 - frac)*TRECHO
    local r = i == 0 and 1 - frac or 1
    local ci = curva[(base + i) % n + 1]
    x = x + dx*r + ci*r*r/2
    dx = dx + ci*r
    MX[i + 1] = x
    local s2 = F/zi
    local x2, y2 = W/2 + (x - camx)*s2, hor + (camy - alt[(base + i + 1) % n + 1])*s2
    X[i + 1], Y[i + 1], S[i + 1], Z[i + 1] = x2, y2, s2, zi
    if y2 < ymin and y1 > y2 then
      local de, ate = max(0, math.ceil(y2 - .5)), min(ymin, math.ceil(y1 - .5)) - 1
      for y = ate, de, -1 do
        local a = (y + .5 - y2)/(y1 - y2)
        local e = s2 + (s1 - s2)*a
        local cx = x2 + (x1 - x2)*a
        local z = F/e
        local ws = MEIA*e
        local mundo = camz + z
        local vk = nivel(z*z/1000/.094, 8)
        local linhas = 256/2^vk
        local linha = 512 - 512/2^vk + floor((mundo % 24)/24*linhas)
        -- chão
        local k = nivel(256/ws, 7)
        local tx = 256/2^k
        local periodo = tx*2
        image(nomesC[k], 0, y, W, 1, {src={(-cx/ws*tx) % periodo, linha, W/ws*tx, 1}})
        -- asfalto
        local kp = min(k, 6)
        image(nomesP[kp], cx - ws*1.25, y, ws*2.5, 1, {src={0, linha, 640/2^kp, 1}})
        local v0 = mundo % volta
        if v0 > P.BOX1 and v0 < P.BOX2 then
          box(cx + ws*1.16, y, ws*.79, 1, v0 % 12 < 6 and 0x5a5866 or 0x54525f)
          if v0 < P.BOX1 + 25 or v0 > P.BOX2 - 25 or v0 % 6 < 3 then box(cx + ws*1.16, y, max(1, ws*.03), 1, 0xf4c430) end
          box(cx + ws*1.92, y, max(1, ws*.03), 1, 0xf0f0f4)
        elseif v0 < 5 then
          local par = floor(v0/1.25)
          for b = 0, 9 do box(cx + ws*(-1 + b*.2), y, ws*.2 + 1, 1, (b + par) % 2 == 0 and 0xf4f4f8 or 0x18141e) end
        end
        if z > 120 then box(0, y, W, 1, p.nevoa, min(.82, (z - 120)/520)) end
      end
      ymin = min(ymin, max(0, de))
    end
    C[i + 1] = ymin
    x1, y1, s1 = x2, y2, s2
  end

  -- carros por trecho
  local por = {}
  for _, c in ipairs(v.carros or {}) do
    if c ~= v.jogador then
      local d = c.z - camz
      if d > 3.6 and d < M.LONGE*TRECHO - 10 then
        local i = floor(d/TRECHO + frac)
        por[i] = por[i] or {}
        table.insert(por[i], c)
      end
    end
  end
  local meu = v.jogador and floor(M.ATRAS/TRECHO + frac)

  local function desenhar_carro(c, i, d)
    local s = F/d
    local a = clamp(d/TRECHO + frac - i, 0, 1)
    -- posição dentro do trecho, em metros, para não tremer
    local xa, xb = MX[i], MX[i + 1]
    local ya = P.alturaEm(p, camz + d)
    local mx = xa + (xb - xa)*a + c.u*MEIA
    local sx, sy = W/2 + (mx - camx)*s, hor + (camy - ya)*s
    local w = 3.03*s
    if sx < -w or sx > W + w then return end
    local corte = i > 0 and C[i] or H
    if d < 12 then corte = H end
    -- coluna 0 aponta 21 graus para a esquerda, 6 é reto e 12 aponta para a direita
    local giro = c == v.jogador and (c.dir or 0)*13
      or math.deg(math.atan(xb - xa, TRECHO)) - math.deg(math.atan(mx - camx, d))*.9
    local col = clamp(floor(M.RETO + giro/PASSO + .5), 0, 12)
    local balanco = 0
    if c == v.jogador and c.v > 5 then
      local fora = math.abs(c.u) > 1.13 and not P.noBox(p, c.z, c.u)
      balanco = fora and q//3 % 3 or (q//7 % 2)
    end
    local esc = w/128
    local function em(lado2, alt2, av) local x3, y3 = ponto(col, lado2, alt2, av); return sx + x3*esc, sy + y3*esc end
    if sy - 2 < corte then sombra(c, sx, sy, w, col) end
    M.carro(c, sx, sy, w, col, corte, balanco)
    if c.nitro and w > 20 and corte > sy - 3 then
      local t = (5 + q % 3*3)*esc
      for lado2 = -1, 1, 2 do
        local fx, fy = em(lado2*.33, .56, -.85)
        brilho(function() circle(fx, fy, t*1.9, 0x2050ff, .35) end)
        circle(fx, fy, t, 0x48b0ff)
        circle(fx, fy, t*.5, 0xf0ffff)
      end
    end
    if (c.freio or noite) and w > 9 and corte > sy - w*.2 then
      brilho(function()
        for lado2 = -1, 1, 2 do
          local fx, fy = em(lado2*.68, .74, -.78)
          fy = fy - balanco
          circle(fx, fy, w*(c.freio and .08 or .035), 0xff2030, .45)
          box(fx - w*.045, fy - w*.018, w*.09, max(1, w*.035), c.freio and 0xff6060 or 0xc02030)
        end
      end)
    end
    if chove and c.v > 20 and w > 14 then
      for j = 1, 5 do
        local fase_j = (q*3 + j*37 + c.n*11) % 30
        circle(sx + ((j - 3)*.2)*w, sy - fase_j*w*.007, w*(.03 + fase_j*.0035), 0xc8d4e0, .28*(1 - fase_j/30))
      end
    end
  end

  -- de longe para perto
  local beira = p.beira
  for i = M.LONGE, pa, -1 do
    local e = S[i + 1]
    local b = beira[(base + i + 1) % n]
    if b and Z[i + 1] > 5 then
      local alfa = min(1, (M.LONGE - i)/22)
      local corte = C[i + 1]
      for k = 1, #b do
        local o = b[k]
        local ox = X[i + 1] + o[2]*MEIA*e
        if o[1] == "placa" then
          if ox > -60 and ox < W + 60 then placa(ox, Y[i + 1], o[3]*1.9*e, o[4], corte) end
        else
          local sp = P.sprites[o[1]]
          local w = o[3]*e*sp.w/sp.h
          if ox + w > 0 and ox - w < W then
            objeto(o[1], sp.w, sp.h, ox, Y[i + 1] + 1, w, corte, alfa)
            if o[1] == "poste" and e > 2 and Y[i + 1] - o[3]*e < corte then
              brilho(function() circle(ox, Y[i + 1] - o[3]*e*.93, .9*e, 0xff9a50, .12); circle(ox, Y[i + 1] - o[3]*e*.93, .5*e, 0xffc080, .25) end)
            end
          end
        end
      end
    end
    local vb = (base + i + 1)*TRECHO % volta
    if vb >= P.BOX1 + 60 and vb <= P.BOX2 - 60 and vb % 20 == 0 and Z[i + 1] > 5 and e > 1 then
      garagem(X[i + 1] + 2.2*MEIA*e, Y[i + 1] + 1, e, C[i + 1], vb//20)
    end
    if por[i] then
      table.sort(por[i], function(a, c) if a.z ~= c.z then return a.z > c.z end return a.n < c.n end)
    end
    local feito = meu ~= i
    for _, c in ipairs(por[i] or {}) do
      if not feito and c.z < v.jogador.z then desenhar_carro(v.jogador, i, M.ATRAS); feito = true end
      desenhar_carro(c, i, c.z - camz)
    end
    if not feito then desenhar_carro(v.jogador, i, M.ATRAS) end
  end

  if noite and v.jogador then
    brilho(function()
      local cx, fx = W/2 + (v.jogador.u*MEIA - camx)*F/M.ATRAS, W/2 + (X[9] - W/2)*.9
      for i = 1, 5 do
        polygon({cx - 22 - i*8, 214, cx + 22 + i*8, 214, fx + 6 + i*6, 150 - i*5, fx - 6 - i*6, 150 - i*5}, 0xffe0a0, .035)
      end
    end)
  end
  if chove then M.chuva(q, v.jogador and v.jogador.v or 20) end
end

function M.chuva(q, vel)
  local f = 1 + vel/60
  for i = 1, 70 do
    local a = i*137.5 % 480
    local passo = (q*(7 + i % 4) + i*61) % 300
    local dx = (a - 240)/240*f*3
    line(a + dx*passo/40, passo - 20, a + dx*(passo + 10)/40, passo - 10 + f*2, 0xc4d4e4, 1, .38)
  end
end
return M
