-- Quinta Marcha: regras. Velocidades em m/s, distâncias em metros, tempos em quadros (60 por segundo).
local P = require("pista")
local DT = 1/60
local LARGADA = 210          -- quadros até a luz verde
local PASSA = 5              -- precisa chegar até esta posição para avançar
local POR_VOLTA = 40         -- combustível gasto por volta com consumo 1
local clamp = adam.clamp

local function modelo(c) return P.carros[c.modelo] end
local function fase(s, nome) s.fase, s.t, s.foco = nome, 0, 1 end

local function musica(s, nome, volume)
  adam.hush(s, "musica", .3)
  adam.mix(s, "musica", 1)
  adam.play(s, nome, {loop=true, group="musica", volume=volume or .45, fade=.3})
end

-- Motor: seis gravações da mesma máquina em rotações crescentes, misturadas conforme o giro.
local function motor_liga(s)
  s.motor = {}
  for i = 1, 6 do
    s.motor[i] = 0
    adam.mix(s, "m" .. i, 0)
    adam.play(s, "motor" .. i, {loop=true, group="m" .. i, volume=.3})
  end
end
local function motor_som(s, giro, volume)
  if not s.motor then return end
  local p = 1 + clamp(giro, 0, 1)*5
  for i = 1, 6 do
    local v = math.floor(math.max(0, 1 - math.abs(p - i))*volume*20 + .5)/20
    if v ~= s.motor[i] then s.motor[i] = v; adam.mix(s, "m" .. i, v) end
  end
end
local function motor_desliga(s)
  for i = 1, 6 do adam.hush(s, "m" .. i, .2) end
  s.motor = nil
end
-- Marcha e giro só servem para o som e o painel.
local function cambio(v, vmax)
  local a = clamp(v/vmax, 0, 1.3)
  local m = math.min(4, math.floor(a*5))
  return m + 1, clamp(.25 + .7*(a*5 - m), 0, 1)
end

local function abrir_titulo(s)
  fase(s, "titulo"); s.corrida, s.carros, s.fx, s.pausa = nil, nil, nil, nil
  s.pista = 2
  musica(s, "m_menu")
end

local function abrir_pista(s)
  s.pista = s.camp.etapa
  fase(s, "pista"); s.corrida, s.carros = nil, nil
end

local function abrir_corrida(s)
  local p = P.lista[s.pista]
  fase(s, "largada")
  s.fx = {seed=7}
  s.corrida = {t=0, total=p.voltas*p.volta, volta=1, inicio=0, ceu=0}
  -- grade: os rivais variam um pouco de corrida para corrida e o jogador sempre larga em último
  local ordem = {}
  for i = 1, #P.pilotos do ordem[i] = i end
  adam.shuffle(ordem, s)
  local function novo(n, nome, lugar, mod, pele)
    return {n=n, nome=nome, modelo=mod, pele=pele, z=-6 - (lugar - 1)*7.5, u=lugar % 2 == 1 and -.45 or .45, v=0, comb=100}
  end
  s.carros = {novo(1, "Você", 12, s.camp.carro, 1)}
  s.carros[1].nitros, s.carros[1].dir = 3, 0
  for lugar, i in ipairs(ordem) do
    local c = novo(i + 1, P.pilotos[i], lugar, (i + s.camp.carro) % 4 + 1, i % 2 + 2)
    c.ritmo = .875 + .009*s.pista + .011*(i*5 % 7) + .02*adam.random(s)
    c.alvo = c.u
    s.carros[lugar + 1] = c
  end
  adam.hush(s, "musica", .3)
  adam.play(s, "grid", {volume=.6, group="jingle"})
  if p.id == "chuva" then adam.play(s, "chuva", {loop=true, volume=.35, group="tempo", fade=1}) end
  motor_liga(s)
end

local function fechar_corrida(s)
  motor_desliga(s)
  adam.hush(s, "tempo", .5); adam.hush(s, "jingle", .3); adam.hush(s, "pneu", .1)
end

local function velocidade_segura(p, z, v, ader)
  local pior = 0
  for d = 0, 60 + v*.4, 15 do pior = math.max(pior, math.abs(P.curvaEm(p, z + d))) end
  if pior < .02 then return 999 end
  return 82*math.sqrt(11*ader*.88/(58*pior))
end

local function cruzou(s, c, p, antes)
  local total = s.corrida.total
  if not c.fim and c.z >= total then
    c.fim = s.corrida.t - (c.z - total)/math.max(1, c.v)*60
    return true
  end
end

local function rival(s, c, p)
  local m, j = modelo(c), s.carros[1]
  local v = c.z % p.volta
  -- elástico leve: quem dispara alivia, quem fica para trás aperta
  local folga = clamp((c.z - j.z)/5000, -.04, .05)
  local alvo = m.vmax*(c.ritmo or .95)*(1 - folga)
  alvo = math.min(alvo, velocidade_segura(p, c.z, c.v, m.ader*p.aderencia)*(c.ritmo or .95)*1.03)
  -- parada no box quando o tanque não dá para o resto
  local falta = (s.corrida.total - c.z)/p.volta*POR_VOLTA*m.gasto
  if not c.fim and c.z > 0 and v < 60 and c.comb < falta and c.comb < 60 then c.box = true end
  if c.box and (c.comb >= math.min(100, falta + 3) or v > P.BOX2 - 30) then c.box = nil; c.alvo = .5 end
  local lado = c.alvo or 0
  if c.box then lado = 1.55 end
  -- desvia de quem está mais lento à frente
  if not c.box and s.corrida.t % 6 == c.n % 6 then
    for _, o in ipairs(s.carros) do
      local d = o.z - c.z
      if o ~= c and d > 0 and d < 34 and o.v < c.v + 1 and math.abs(o.u - lado) < .42 then
        lado = o.u > 0 and o.u - .62 or o.u + .62
        c.alvo = clamp(lado, -.72, .72)
        break
      end
    end
  end
  c.u = c.u + clamp((lado - c.u)*1.6, -.75, .75)*DT*math.min(1, c.v/20)
  local dentro = P.noBox(p, c.z, c.u)
  if dentro then
    alvo = math.min(alvo, 36)
    c.comb = math.min(100, c.comb + 34*DT)
  end
  if c.v < alvo then c.v = math.min(alvo, c.v + m.acel*1.05*(1 - (c.v/(m.vmax*1.1))^1.6)*DT)
  else c.v = math.max(alvo, c.v - (dentro and 55 or 30)*DT) end
  c.freio = c.v > alvo + 3 or nil
  c.z = c.z + c.v*DT
  if c.z > 0 then c.comb = math.max(8, c.comb - c.v*DT/p.volta*POR_VOLTA*m.gasto) end
  cruzou(s, c, p)
end

local function poeira(s, cor, n, x, y, vel)
  if #(s.fx.particles or {}) > 70 then return end
  adam.burst(s.fx, n, {x=x, y=y, speed=vel or 60, variation=1, angle=-math.pi/2, spread=2.2, gravity=70, life=30, size=3, color=cor})
end

-- Tela: onde o carro do jogador é desenhado (o mundo segue 82% do deslocamento lateral).
local function tela_x(c) return 240 + c.u*P.MEIA*.18*300/7.1 end

local function batida(s, forca)
  s.corrida.tremor = math.max(s.corrida.tremor or 0, forca)
  adam.play(s, "batida", {volume=clamp(forca/14, .2, .8)})
end

local function jogador(s, c, p, input, tap)
  local m, r = modelo(c), s.corrida
  local dentro = P.noBox(p, c.z, c.u)
  local fora = math.abs(c.u) > 1.13 and not dentro
  local vmax, acel = m.vmax, m.acel
  -- nitro
  if (tap.action or tap.boost) and c.nitros > 0 and not c.nitro and not dentro and c.comb > 0 and c.v > 10 then
    c.nitros, c.nitro = c.nitros - 1, math.floor(130*(m.nitro or 1))
    adam.tone(s, 300, {wave="noise", duration=1.6, attack=.05, release=1, volume=.22})
  end
  if c.nitro then
    vmax, acel = vmax + 22, acel + 14
    c.nitro = c.nitro - 1
    if c.nitro <= 0 then c.nitro = nil end
  end
  if c.comb <= 0 then vmax = 22 end
  -- velocidade
  if input.down then c.v = c.v - 38*DT
  elseif (input.up or c.nitro) and c.v < vmax then c.v = c.v + acel*(1 - (c.v/vmax)^1.6)*DT
  else c.v = c.v - (c.v > vmax and 14 or 6)*DT end
  c.freio = input.down and c.v > 1 or nil
  local ladeira = (P.alturaEm(p, c.z + 5) - P.alturaEm(p, c.z))/5
  if c.v > 5 then c.v = c.v - ladeira*22*DT end
  if fora and c.v > 35 then c.v = c.v - 48*DT end
  if dentro then
    if c.v > 36 then c.v = math.max(36, c.v - 60*DT) end
    if c.comb < 100 then
      c.comb = math.min(100, c.comb + 34*DT)
      if s.t % 8 == 0 then adam.tone(s, 500 + c.comb*5, {duration=.05, wave="square", volume=.06}) end
    end
  end
  c.v = math.max(0, c.v)
  -- direção contra a força da curva
  local quer = (input.right and 1 or 0) - (input.left and 1 or 0)
  c.dir = c.dir + clamp(quer - c.dir, -.14, .14)
  local curva = P.curvaEm(p, c.z)
  local ader = m.ader*p.aderencia
  local forca = 58*curva*(c.v/82)^2
  c.u = c.u + (c.dir*11*ader*math.min(1, c.v/25) - forca)/P.MEIA*DT
  c.u = clamp(c.u, -3.2, 3.2)
  c.canta = not fora and c.v > 45 and math.abs(forca) > 6.5*ader and c.dir*curva > 0 or nil
  -- avanço e batidas com o que fica na beira
  local antes = c.z
  c.z = c.z + c.v*DT
  r.ceu = r.ceu + curva*c.v*DT
  if c.z > 0 then c.comb = math.max(0, c.comb - c.v*DT/p.volta*POR_VOLTA*m.gasto*(input.up and 1 or .55)*(c.nitro and 1.3 or 1)) end
  local a, b = math.floor(antes/P.TRECHO), math.floor(c.z/P.TRECHO)
  if b > a and math.abs(c.u) > 1.05 then
    for _, o in ipairs(p.beira[b % p.n] or {}) do
      local meia = P.batidas[o[1]]
      if meia and math.abs(c.u - o[2]) < meia + .15 then
        batida(s, 4 + c.v/8)
        poeira(s, 0xffd070, 10, tela_x(c), 225, 110)
        c.v = c.v*.22
        c.u = c.u + (c.u > 0 and -.35 or .35)
        break
      end
    end
  end
  -- efeitos
  local x = tela_x(c)
  if fora and c.v > 8 and s.t % 3 == 0 then poeira(s, p.id == "chuva" and 0x5a6a50 or p.id == "noite" and 0x5a3a7a or 0xb89a68, 2, x + (s.t % 2 == 0 and -34 or 34), 243) end
  if c.canta and s.t % 5 == 0 then poeira(s, 0xd8d8e0, 1, x + (curva > 0 and -36 or 36), 243, 30) end
  if c.canta and s.t % 14 == 0 then adam.tone(s, 640 + 60*(s.t % 3), {wave="noise", duration=.22, volume=.07, group="pneu"}) end
  -- voltas
  local volta = math.max(1, math.floor(c.z/p.volta) + 1)
  if volta > r.volta then
    local q = r.t - r.inicio
    r.ultima, r.inicio, r.aviso = q, r.t, s.t
    r.melhor = math.min(r.melhor or 1e9, q)
    if adam.record(s, "volta_" .. p.id, q, "min") then r.recorde = true; r.novo = s.t else r.novo = nil end
    r.volta = volta
    if volta == p.voltas then
      adam.play(s, "ultima", {volume=.55, group="jingle"})
    elseif volta < p.voltas then adam.tone(s, 880, {duration=.15, wave="square", volume=.12}) end
  end
  if cruzou(s, c, p) then
    r.lugar = 1
    for _, o in ipairs(s.carros) do if o ~= c and o.fim and o.fim < c.fim then r.lugar = r.lugar + 1 end end
    c.freio, c.nitro, c.canta = nil, nil, nil
    fase(s, "chegada")
    adam.hush(s, "musica", 1)
    musica(s, r.lugar == 1 and "m_melhor" or r.lugar <= PASSA and "m_bom" or "m_ruim", .5)
  end
end

local function esbarroes(s)
  local lista = s.carros
  for i = 1, #lista do
    for k = i + 1, #lista do
      local a, b = lista[i], lista[k]
      local dz, du = b.z - a.z, b.u - a.u
      if math.abs(dz) < 4.4 and math.abs(du) < .4 then
        local tras, frente = a, b
        if dz < 0 then tras, frente = b, a end
        if math.abs(du) < .3 and tras.v > frente.v then
          if tras.n == 1 or frente.n == 1 then batida(s, 2 + (tras.v - frente.v)/4) end
          local v = frente.v
          frente.v = math.min(v + (tras.v - v)*.5, 92)
          tras.v = v*.9
          tras.z = math.min(tras.z, frente.z - 4.4)
        else
          local lado = du >= 0 and 1 or -1
          a.u, b.u = a.u - lado*.012, b.u + lado*.012
        end
      end
    end
  end
end

local function correr(s, input, tap)
  local p, r = P.lista[s.pista], s.corrida
  r.t = r.t + 1
  if s.carros[1].fim then
    -- depois da bandeirada o carro segue sozinho
    local c = s.carros[1]
    c.dir = 0
    if math.abs(c.u) > .8 then c.alvo = 0 end
    rival(s, c, p)
    r.ceu = r.ceu + P.curvaEm(p, c.z)*c.v*DT
  else jogador(s, s.carros[1], p, input, tap) end
  for i = 2, #s.carros do rival(s, s.carros[i], p) end
  esbarroes(s)
  local c = s.carros[1]
  local _, giro = cambio(c.v, modelo(c).vmax)
  motor_som(s, giro, s.fase == "chegada" and .5 or 1)
end

local function abrir_resultado(s)
  local r = s.corrida
  -- quem ainda não chegou recebe o tempo que faria no ritmo da corrida
  for _, c in ipairs(s.carros) do
    if not c.fim then c.fim = r.t + (r.total - c.z)/math.max(30, c.z/math.max(1, r.t)*60)*60 end
  end
  r.ordem = {}
  for i, c in ipairs(P.ordem(s)) do
    r.ordem[i] = {n=c.n, nome=c.nome, fim=c.fim, pontos=P.pontos[i] or 0}
    if c.n == 1 then r.lugar = i end
  end
  r.passou = r.lugar <= PASSA
  adam.record(s, "corrida_" .. P.lista[s.pista].id, s.carros[1].fim, "min")
  if r.passou then
    for _, l in ipairs(r.ordem) do s.camp.pontos[l.n] = s.camp.pontos[l.n] + l.pontos end
    s.camp.lugares[#s.camp.lugares + 1] = r.lugar
    s.camp.etapa = s.camp.etapa + 1
  end
  r.tabela = {}
  for n, pts in ipairs(s.camp.pontos) do r.tabela[n] = {n=n, nome=n == 1 and "Você" or P.pilotos[n - 1], pontos=pts} end
  table.sort(r.tabela, function(a, b) if a.pontos ~= b.pontos then return a.pontos > b.pontos end return a.n < b.n end)
  if s.camp.etapa > #P.lista then
    s.persist.camp = nil
    for i, l in ipairs(r.tabela) do if l.n == 1 then r.final = i end end
    r.recorde_camp = adam.record(s, "campeonato", s.camp.pontos[1], "max")
  else
    s.persist.camp = {carro=s.camp.carro, etapa=s.camp.etapa, pontos={table.unpack(s.camp.pontos)}, lugares={table.unpack(s.camp.lugares)}}
  end
  fechar_corrida(s)
  fase(s, "resultado")
end

local function bip(s, hz) adam.tone(s, hz or 520, {duration=.06, wave="square", volume=.1}) end

-- Lista vertical por teclado: devolve o número da opção confirmada.
local function escolher(s, n, tap)
  s.foco = s.foco or 1
  if tap.down then s.foco = s.foco % n + 1; bip(s) end
  if tap.up then s.foco = (s.foco - 2) % n + 1; bip(s) end
  if tap.start or tap.action then bip(s, 780); return s.foco end
end

local telas = {}

function telas.titulo(s, input, tap)
  if s.t == 1 and s.frame < 2 then musica(s, "m_menu"); s.pista = 2 end
  local salvo = s.persist.camp
  local op = escolher(s, salvo and 2 or 1, tap)
  if not op then return end
  if salvo and op == 1 then
    s.camp = {carro=salvo.carro, etapa=salvo.etapa, pontos={table.unpack(salvo.pontos)}, lugares={table.unpack(salvo.lugares)}}
    abrir_pista(s)
  else fase(s, "carro"); s.foco = 1 end
end

function telas.carro(s, input, tap)
  if tap.right then s.foco = s.foco % 4 + 1; bip(s) end
  if tap.left then s.foco = (s.foco - 2) % 4 + 1; bip(s) end
  if tap.secondary then return abrir_titulo(s) end
  if tap.start or tap.action then
    bip(s, 780)
    s.camp = {carro=s.foco, etapa=1, pontos={}, lugares={}}
    for i = 1, 12 do s.camp.pontos[i] = 0 end
    abrir_pista(s)
  end
end

function telas.pista(s, input, tap)
  if tap.secondary then return abrir_titulo(s) end
  if (tap.start or tap.action) and s.t > 10 then abrir_corrida(s) end
end

local function pausar(s, tap)
  if not tap.pause then return end
  s.pausa, s.foco = true, 1
  motor_som(s, 0, 0); adam.mix(s, "musica", .3); adam.mix(s, "tempo", .3)
  return true
end

function telas.largada(s, input, tap)
  if pausar(s, tap) then return end
  motor_som(s, input.up and .5 + .1*math.sin(s.t*.4) or .1, .8)
  if s.t == 60 or s.t == 110 or s.t == 160 then adam.tone(s, 440, {duration=.18, wave="square", volume=.14}) end
  if s.t >= LARGADA then
    adam.tone(s, 880, {duration=.5, wave="square", volume=.16})
    fase(s, "corrida")
    musica(s, "m_" .. P.lista[s.pista].id, .42)
  end
end

function telas.corrida(s, input, tap)
  if pausar(s, tap) then return end
  correr(s, input, tap)
end

function telas.chegada(s, input, tap)
  correr(s, {}, {})
  if s.t > 300 or s.t > 90 and tap.start then abrir_resultado(s) end
end

function telas.resultado(s, input, tap)
  if s.t < 30 or not (tap.start or tap.action) then return end
  bip(s, 780)
  if not s.corrida.passou then musica(s, "m_menu"); return abrir_pista(s) end
  fase(s, "tabela")
end

function telas.tabela(s, input, tap)
  if s.t < 20 or not (tap.start or tap.action) then return end
  bip(s, 780)
  if s.camp.etapa > #P.lista then
    fase(s, "campeao")
    musica(s, s.corrida.final <= 3 and "m_melhor" or "m_bom", .5)
  else musica(s, "m_menu"); abrir_pista(s) end
end

function telas.campeao(s, input, tap)
  if s.t % 12 == 0 and s.corrida.final <= 3 and #(s.fx.particles or {}) < 90 then
    local cores = {0xffd040, 0xff5a78, 0x58d8f0, 0x9af06a}
    adam.burst(s.fx, 6, {x=40 + 400*adam.random(s.fx), y=-4, speed=40, variation=1.2, angle=math.pi/2, spread=2.6, gravity=40, life=200, size=3,
      color=cores[s.t//12 % 4 + 1]})
  end
  if s.t > 60 and (tap.start or tap.action) then abrir_titulo(s) end
end

function step(s, input)
  local tap = adam.edges(s, input)
  if s.pausa then
    if tap.pause then s.foco = 1 end
    local op = tap.pause and 1 or escolher(s, 3, tap)
    if op then
      s.pausa = nil
      adam.mix(s, "musica", 1); adam.mix(s, "tempo", 1)
      if op == 2 then fechar_corrida(s); abrir_corrida(s)
      elseif op == 3 then fechar_corrida(s); abrir_titulo(s) end
    end
    return s
  end
  s.t = s.t + 1
  if s.fx then adam.particles(s.fx) end
  if s.corrida and s.corrida.tremor then
    s.corrida.tremor = s.corrida.tremor*.86
    if s.corrida.tremor < .4 then s.corrida.tremor = nil end
  end
  telas[s.fase](s, input, tap)
  return s
end
