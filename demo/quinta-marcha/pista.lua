-- Pistas: traçado, relevo e o que fica na beira. Só funções puras: regras e desenho usam as
-- mesmas contas. Distâncias em metros; u é a posição de lado, com a pista de -1 a 1.
local P = {TRECHO=5, MEIA=5.5, BOX1=40, BOX2=330}

-- Sprites de beira: w e h em pontos (cada arquivo traz as versões 1/2, 1/4 e 1/8 ao lado).
P.sprites = {
  arvore1={w=88, h=168}, arvore2={w=72, h=176}, moita1={w=72, h=56}, pedra1={w=88, h=64},
  torta1={w=136, h=168}, torta2={w=120, h=160}, seca1={w=112, h=176}, pedra2={w=136, h=88},
  pinho1={w=128, h=192}, pinho2={w=96, h=200}, seca2={w=88, h=176}, pedra3={w=104, h=72},
  samambaia={w=144, h=48}, capim={w=64, h=48}, abeto={w=80, h=176}, palmeira={w=128, h=216},
  poste={w=24, h=120}, predio1={w=144, h=256}, predio2={w=104, h=256}, predio3={w=216, h=176},
  predio4={w=128, h=176},
}

-- Trechos: {quantos, curva (positiva vira à direita), subida em metros}
-- Mata: {sprite, altura em metros, u mínimo, u máximo, batida?}
P.lista = {
  {id="dia", nome="Vale dos Pinheiros", clima="Manhã de sol", voltas=3, aderencia=1, nevoa=0x7b86e0,
   trechos={{50,0,0},{40,.07,4},{30,0,6},{44,-.13,-6},{30,0,-4},{26,.2,0},{20,0,3},{26,-.2,3},{46,0,10},
            {50,.1,-8},{24,0,-8},{36,.16,4},{40,-.06,8},{30,0,-6},{44,-.17,-6},{40,0,4},{40,.12,0},{50,0,0}},
   mata={{"abeto",11,1.7,5},{"arvore1",10,1.8,6},{"abeto",13,2.4,8},{"moita1",1.8,1.5,3},{"arvore2",11,2,7},{"pedra1",2.2,1.6,4}}},
  {id="poente", nome="Serra do Poente", clima="Fim de tarde", voltas=3, aderencia=1, nevoa=0xd8586a,
   trechos={{46,0,0},{36,-.12,10},{24,0,12},{36,.18,8},{30,-.2,-4},{40,0,-16},{30,.24,-6},{24,0,8},{50,-.1,14},
            {30,0,-10},{30,.22,-10},{22,-.22,0},{40,0,12},{46,.14,4},{34,0,-14},{34,-.2,-6},{40,.05,0},{50,0,0}},
   mata={{"torta1",10,1.8,5},{"capim",1.5,1.4,4},{"pedra2",3.4,1.7,5},{"seca1",9,1.8,6},{"torta2",9,2,7},{"capim",1.8,1.4,3},{"pedra2",6,3,8}}},
  {id="chuva", nome="Passo da Garoa", clima="Chuva", voltas=3, aderencia=.8, nevoa=0x8a99a6,
   trechos={{50,0,0},{40,.1,8},{30,-.14,6},{30,0,10},{36,-.16,-4},{26,.16,-8},{40,0,-10},{46,.12,6},{24,-.19,6},
            {30,0,12},{40,-.08,-6},{30,.18,-12},{26,-.18,-4},{44,0,8},{40,.13,0},{34,-.1,-8},{54,0,0}},
   mata={{"pinho1",12,1.8,5},{"pinho2",14,2,7},{"samambaia",1.4,1.5,3},{"pedra3",2.6,1.6,4},{"seca2",10,1.9,6},{"pinho1",10,2.4,8}}},
  {id="noite", nome="Avenida Neon", clima="Noite", voltas=3, aderencia=1, nevoa=0x43216e,
   trechos={{56,0,0},{30,.18,0},{40,0,5},{26,-.24,0},{26,.24,0},{44,0,-5},{50,-.12,8},{30,0,6},{26,.26,-4},{40,0,-10},
            {24,-.26,0},{24,0,4},{24,.22,0},{46,-.09,6},{36,0,-8},{30,-.23,-2},{40,.1,0},{54,0,0}},
   mata={{"palmeira",9,1.6,2.2},{"predio1",22,4.6,8},{"palmeira",10,1.7,3},{"predio2",26,4.4,8},{"predio3",13,5,8},{"predio4",15,4.6,8}}},
}
P.batidas = {arvore1=.14, arvore2=.12, abeto=.12, pedra1=.35, torta1=.16, torta2=.16, seca1=.14, pedra2=.45,
  pinho1=.12, pinho2=.12, pedra3=.4, seca2=.1, palmeira=.1, poste=.08, placa=.3, predio1=1.2, predio2=1, predio3=1.6, predio4=1}

local function suave(t) return t*t*(3 - 2*t) end

local function montar(p)
  local curva, alto, semente, y = {}, {}, {seed=p.id == "dia" and 11 or p.id == "poente" and 23 or p.id == "chuva" and 37 or 51}, 0
  for k, t in ipairs(p.trechos) do
    local n, c, sobe = t[1], t[2], t[3]
    if k == #p.trechos then sobe = -y end -- a volta fecha na altura em que começou
    for i = 0, n - 1 do
      local a = i/n
      curva[#curva+1] = c * suave(math.min(1, a*4, (1 - a)*4))
      alto[#alto+1] = y + sobe*suave(a)
    end
    y = y + sobe
  end
  p.n, p.curva, p.alto = #curva, curva, alto
  p.volta = p.n * P.TRECHO
  -- beira da estrada: objetos por trecho, sempre os mesmos
  p.beira = {}
  local function por(i, o) i = i % p.n; p.beira[i] = p.beira[i] or {}; table.insert(p.beira[i], o) end
  for i = 0, p.n - 1 do
    local box = i*P.TRECHO < P.BOX2 + 20
    for lado = -1, 1, 2 do
      if adam.random(semente) < (p.id == "noite" and .2 or .5) then
        local m = p.mata[math.floor(adam.random(semente)*#p.mata) + 1]
        local u = m[3] + adam.random(semente)*(m[4] - m[3])
        if box and lado == 1 then u = u + 1.1 end
        por(i, {m[1], lado*u, m[2]*(.85 + .3*adam.random(semente))})
      end
      if p.id == "noite" and i % 8 == (lado == 1 and 0 or 4) and not (box and lado == 1) then por(i, {"poste", lado*1.38, 6.5}) end
    end
    local c = curva[i + 1]
    if math.abs(c) > .15 and i % 5 == 0 then por(i, {"placa", c > 0 and -1.45 or 1.45, 1.7, c > 0 and 1 or -1}) end
  end
end

-- Mapa visto de cima, de 0 a 1. A volta é fechada à força: a correção se espalha pelo traçado.
local function mapear(p)
  local soma = 0
  for i = 1, p.n do soma = soma + p.curva[i]/5 end
  local ajuste, ang, x, y = (2*math.pi - soma)/p.n, 0, 0, 0
  local pts = {}
  for i = 1, p.n do
    if i % 6 == 1 then pts[#pts+1] = {x, y} end
    ang = ang + p.curva[i]/5 + ajuste
    x, y = x + math.sin(ang), y - math.cos(ang)
  end
  local x0, y0, x1, y1 = 1e9, 1e9, -1e9, -1e9
  for i, q in ipairs(pts) do
    local a = (i - 1)/#pts
    q[1], q[2] = q[1] - x*a, q[2] - y*a
    x0, y0, x1, y1 = math.min(x0, q[1]), math.min(y0, q[2]), math.max(x1, q[1]), math.max(y1, q[2])
  end
  local lado = math.max(x1 - x0, y1 - y0)
  for _, q in ipairs(pts) do
    q[1], q[2] = (q[1] - (x0 + x1)/2)/lado + .5, (q[2] - (y0 + y1)/2)/lado + .5
  end
  p.mapa = pts
end
for _, p in ipairs(P.lista) do montar(p); mapear(p) end

function P.curvaEm(p, z) return p.curva[math.floor(z/P.TRECHO) % p.n + 1] end
function P.alturaEm(p, z)
  local a = z/P.TRECHO
  local i, f = math.floor(a), a % 1
  local y0, y1 = p.alto[i % p.n + 1], p.alto[(i + 1) % p.n + 1]
  return y0 + (y1 - y0)*f
end
function P.noBox(p, z, u)
  local v = z % p.volta
  return z > 0 and v > P.BOX1 and v < P.BOX2 and u > 1.16
end

-- Carros: velocidade em m/s, aceleração, aderência e consumo.
P.carros = {
  {id="vulto", nome="Vulto", frase="Equilibrado em tudo", vmax=82, acel=15, ader=1, gasto=1, cor=0xc83232},
  {id="raia", nome="Raia", frase="Voa na reta e bebe muito", vmax=87, acel=13.5, ader=.95, gasto=1.22, cor=0x3c6ee6},
  {id="tatu", nome="Tatu", frase="Gruda na curva e gasta pouco", vmax=79, acel=18.5, ader=1.12, gasto=.78, cor=0xf0b030},
  {id="cometa", nome="Cometa", frase="Nitro mais longo", vmax=83.5, acel=14.5, ader=.98, gasto=1.08, nitro=1.45, cor=0xf0f0f4},
}
P.pilotos = {"Otto", "Dara", "Ynaê", "Bento", "Kaori", "Rui", "Selma", "Igor", "Malu", "Téo", "Nadir"}
P.pontos = {20, 15, 12, 10, 8, 6, 4, 3, 2, 1}

-- Classificação da corrida: quem chegou antes, depois quem andou mais.
function P.ordem(s)
  local lista = {}
  for i, c in ipairs(s.carros) do lista[i] = c end
  table.sort(lista, function(a, b)
    if (a.fim or 1e9) ~= (b.fim or 1e9) then return (a.fim or 1e9) < (b.fim or 1e9) end
    if a.z ~= b.z then return a.z > b.z end
    return a.n < b.n
  end)
  return lista
end
function P.tempo(q)
  if not q then return "--'--\"--" end
  local cent = math.floor(q*100/60 + .5)
  return string.format("%d'%02d\"%02d", cent//6000, cent//100 % 60, cent % 100)
end
return P
