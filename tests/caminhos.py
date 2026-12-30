"""Caminhos em volta do que não se move: paredes, rampas, vãos, lajes, pulos e quem voa em 2D."""
import unittest

from cenas import ComCenas
from partida import diferenca, diferencas, resumos

# seek(from, to, opções) devolve os pontos e se chegou; cada caso confere os dois.
AJUDA = """state.me = hero(v(0, 0.95, 0))
local function seek(a, b, more)
	local o = { flat = FLAT, radius = 0.3 }
	for name, value in more or {} do o[name] = value end
	local way, whole = physics.way(a, b, o)
	local far, last = 0, a
	for _, at in way do far += vector.magnitude((at - last) * v(1, 0, 1)) last = at end
	return way, whole, far
end
"""

EM_3D = {
    "reto no aberto": (AJUDA + """
local way, whole, far = seek(v(-3, 1, -2), v(5, 1, 3))
assert(whole and #way == 1, #way) near(way[1].x, 5) near(way[1].y, 0) near(way[1].z, 3)""", "", 1),
    "contorna a parede com folga": (AJUDA + """solid(v(0, 1, 0), v(0.4, 2, 6))
local way, whole, far = seek(v(-3, 1, 0), v(3, 1, 0))
assert(whole and far > 8.5 and far < 10, far)
for _, at in way do assert(math.abs(at.x) > 0.45 or math.abs(at.z) > 3.25, at) end""", "", 1),
    "acha a porta": (AJUDA + """solid(v(0, 1, -3), v(0.4, 2, 4)) solid(v(0, 1, 3), v(0.4, 2, 4))
solid(v(0, 1, 6), v(0.4, 2, 2)) solid(v(0, 1, -6), v(0.4, 2, 2))
local way, whole, far = seek(v(-3, 1, 4), v(3, 1, 4))
assert(whole and far < 12, far)""", "", 1),
    "sem saída, chega perto": (AJUDA + """solid(v(5, 1, 0), v(0.4, 2, 4)) solid(v(9, 1, 0), v(0.4, 2, 4))
solid(v(7, 1, 2), v(4.4, 2, 0.4)) solid(v(7, 1, -2), v(4.4, 2, 0.4))
local way, whole = seek(v(0, 1, 0), v(7, 1, 0))
assert(not whole and #way > 0 and vector.magnitude(way[#way] - v(7, 0, 0)) < 3, way[#way])""", "", 1),
    "sobe a rampa até o alto": (AJUDA + """solid(v(6, 1, 0), v(4, 2, 3), { shape = "ramp" }) solid(v(10, 1, 0), v(4, 2, 3))
local way, whole = seek(v(0, 1, 3), v(10, 3, 0))
assert(whole, "não subiu") near(way[#way].y, 2, 0.05)
way, whole = seek(v(0, 1, 3), v(10, 3, 0), { maxSlope = 20 })
assert(not whole, "subiu íngreme demais")""", "", 1),
    "entra na rampa pela ponta, não pela beirada": (AJUDA + """solid(v(6, 1, 0), v(4, 2, 3), { shape = "ramp" }) solid(v(10, 1, 0), v(4, 2, 3))
local way, whole = seek(v(6, 1, 3), v(10, 3, 0)) assert(whole)
local last = v(6, 0, 3)
for _, at in way do
-- A altura da rampa onde a reta cruza a beirada, em z = 1,5: no máximo um degrau.
if last.z > 1.5 and at.z < 1.5 then local t = (last.z - 1.5) / (last.z - at.z)
local x = last.x + (at.x - last.x) * t assert((x - 4) / 2 < 0.35, x) end last = at end""", "", 1),
    "por baixo só se couber": (AJUDA + """solid(v(0, 1.75, 0), v(4, 1.5, 200))
local _, whole = seek(v(-5, 1, 0), v(5, 0.5, 0)) assert(not whole, "coube em pé")
_, whole = seek(v(-5, 1, 0), v(5, 0.5, 0), { height = 0.8 }) assert(whole, "não coube agachado")""", "", 1),
    "a parede que some abre caminho": (AJUDA + """state.other = solid(v(0, 1, 0), v(0.4, 2, 200))
local _, whole = seek(v(-3, 1, 0), v(3, 1, 0)) assert(not whole)""", """
local _, whole = physics.way(v(-3, 1, 0), v(3, 1, 0), { radius = 0.3 })
if f == 1 then assert(not whole) state.other.at = v(0, 9, 0) end
if f == 3 then assert(whole, "ainda fechado") state.other:destroy() solid(v(1, 1, 0), v(0.4, 2, 200)) end
if f == 5 then assert(not whole, "aberto") end""", 6),
    "não atravessa o grupo que o barra": (AJUDA + """solid(v(0, 1, 0), v(0.4, 2, 200), { group = "gate" })
local _, whole = seek(v(-3, 1, 0), v(3, 1, 0)) assert(not whole)
_, whole = seek(v(-3, 1, 0), v(3, 1, 0), { ignores = "gate" }) assert(whole)""", "", 1),
}

NOS_DOIS = {
    "salta o vão": (AJUDA + """solid(v(0, 4, 0), v(8, 1, 10)) solid(v(9, 4, 0), v(6, 1, 10))
local _, whole = seek(v(0, 5.5, 0), v(9, 5.5, 0)) assert(not whole, "andou no ar")
local way
way, whole = seek(v(0, 5.5, 0), v(9, 5.5, 0), { jump = 1.5, pace = 6 }) assert(whole and #way == 3, #way)
_, whole = seek(v(0, 5.5, 0), v(9, 5.5, 0), { jump = 1.5, pace = 2 }) assert(not whole, "foi longe demais")""", "", 1),
    "salta para a laje de cima": (AJUDA + """solid(v(5, 1.4, 0), v(4, 0.2, 10), { oneWay = true })
solid(v(9, 2.8, 0), v(4, 0.2, 10))
local _, whole = seek(v(0, 1, 0), v(9, 4, 0), { jump = 2, pace = 4 }) assert(whole, "não subiu")
_, whole = seek(v(0, 1, 0), v(9, 4, 0), { jump = 1, pace = 4 }) assert(not whole, "subiu demais")""", "", 1),
    "deixa-se cair se for baixo": (AJUDA + """solid(v(0, 2.5, 0), v(4, 1, 10))
local _, whole = seek(v(0, 4, 0), v(8, 1, 0)) assert(not whole)
_, whole = seek(v(0, 4, 0), v(8, 1, 0), { drop = 2 }) assert(not whole)
_, whole = seek(v(0, 4, 0), v(8, 1, 0), { drop = 3.5 }) assert(whole, "não caiu")""", "", 1),
    "quem voa contorna em 2D": (AJUDA + """solid(v(0, 3, 0), v(0.4, 6, 10))
local way, whole = physics.way(v(-3, 2, 0), v(3, 2, 0), { flat = true, floats = true, radius = 0.4 })
assert(whole and #way >= 3, #way)
local top = 0 for _, at in way do top = math.max(top, at.y) end
assert(top > 6.3 and top < 7, top)""", "", 1),
}

VOANDO = {
    "reto, se nada atrapalha": ("", """
local way, whole = physics.way(v(-3, 2, 0), v(5, 6, 4), { floats = true, radius = 0.4 })
assert(whole and #way == 1 and way[1] == v(5, 6, 4))""", 1),
    "passa por cima do muro comprido": ("solid(v(0, 3, 0), v(0.4, 6, 90))", """
local way, whole = physics.way(v(-3, 2, 0), v(3, 2, 0), { floats = true, radius = 0.4 })
local top = 0 for _, at in way do top = math.max(top, at.y) end
assert(whole and top > 6.3 and top < 7.6, top)""", 1),
    "acha a janela": ("solid(v(0, 0, -11), v(0.4, 40, 20)) solid(v(0, 0, 11), v(0.4, 40, 20)) solid(v(0, 12, 0), v(0.4, 16, 2)) solid(v(0, 1, 0), v(0.4, 2, 2))", """
local way, whole = physics.way(v(-4, 1, 5), v(4, 1, 5), { floats = true, radius = 0.4 })
assert(whole, "não achou")
local last = v(-4, 1, 5)
for _, at in way do
if last.x < 0 and at.x >= 0 then local t = last.x / (last.x - at.x) local y = last.y + (at.y - last.y) * t
assert(y > 2.3 and y < 3.7, y) end last = at end""", 1),
    "fechado, chega perto": ("for _, x in { -2, 2 } do solid(v(x, 2, 0), v(0.4, 4.4, 4.4)) solid(v(0, 2, x), v(4.4, 4.4, 0.4)) end solid(v(0, 4, 0), v(4.4, 0.4, 4.4))", """
local way, whole = physics.way(v(-8, 2, 0), v(0, 2, 0), { floats = true, radius = 0.4 })
assert(not whole and #way > 0 and vector.magnitude(way[#way] - v(0, 2, 0)) < 4, way[#way])""", 1),
    "vai sozinho por cima": ("solid(v(0, 2, 0), v(0.4, 4, 60)) state.me = spawn('body', 'travel', { kind = 'moved', shape = "
        "'sphere', size = v(0.6, 0, 0), at = v(-3, 1.5, 0), goTo = v(3, 1.5, 0) })",
        "assert(math.abs(me.at.x) > 0.45 or me.at.y > 4.25, me.at) if f == 330 then assert(me.goDone, me.at) end", 331),
}

# Uma barca entre duas margens, sobre um vão de 8 m; o chão de baixo fica fora do alcance.
MARGENS = """state.me = hero(v(-7, 6.95, 0)) state.me:add("travel")
solid(v(-7, 5, 0), v(6, 2, 8)) solid(v(7, 5, 0), v(6, 2, 8))
state.other = spawn("ferry", { kind = "moved", at = v(-2.9, 5.85, 0), size = v(2, 0.3, 2), ferryTo = v(2.9, 5.85, 0), ferryRest = 1 })
state.me.goTo, state.me.goSpeed = v(8, 7, 0), 3 """
BARCAS = {
    "vai e volta, com paradas": ("state.me = spawn('ferry', { kind = 'moved', at = v(0, 3, 0), size = v(2, 0.3, 2), ferryTo = v(4, 3, 0), ferryRest = 1 })",
        """if f == 90 then assert(me.at.x > 0.3 and me.at.x < 2, `{me.at}`) end
if f == 210 then near(me.at.x, 4, 0.02) assert(me.speed.x == 0) end if f == 420 then near(me.at.x, 0, 0.02) end""", 421),
    "parada quando mandam": ("state.me = spawn('ferry', { kind = 'moved', at = v(0, 3, 0), size = v(2, 0.3, 2), ferryTo = v(4, 3, 0), ferryGoing = false })",
        "me.ferryGoing = f > 100 if f == 100 then near(me.at.x, 0) end if f == 400 then assert(me.at.x > 0.5) end", 401),
    "pega a barca": (MARGENS, """assert(me.at.y > 6.5, `{me.at}`)
if f == 900 then assert(me.goDone and not me.goBlocked, `{me.at}`) near(me.at.x, 8, 0.5) end""", 901),
    "já está na barca": (MARGENS + "state.me.at = v(-2.9, 6.95, 0)", """assert(me.at.y > 6.5, `{me.at}`)
if f == 500 then assert(me.goDone, `{me.at}`) end""", 501),
    "sem a barca, fica na margem": (MARGENS + "state.other:destroy()", """assert(me.at.x < -3.8, `{me.at}`)
if f == 200 then assert(me.goBlocked) end""", 201),
    "sobe no elevador": ("""state.me = hero(v(-4, 0.95, 0)) state.me:add("travel") solid(v(5, 5, 0), v(6, 0.4, 8))
state.other = spawn("ferry", { kind = "moved", at = v(1, 0.1, 0), size = v(1.8, 0.2, 1.8), ferryTo = v(1, 5.1, 0), ferryRest = 1.5 })
state.me.goTo = v(5, 6, 0)""", "if f == 900 then assert(me.goDone, `{me.at}`) near(me.at.y, 6.1, 0.05) end", 901),
}

# Quem anda por conta própria.
VAI = """state.me = hero(v(%s, 0.95, %s), { flat = FLAT }) state.me:add("travel")
state.me.goTo, state.me.goSpeed = v(%s, 1, %s), 4 """

ANDANDO_3D = {
    "contorna a parede e chega": (VAI % (-4, 0, 4, 0) + "solid(v(0, 1, 0), v(0.4, 2, 6))",
        "if f < 60 then assert(not me.goDone) end if f == 220 then assert(me.goDone and not me.goBlocked, me.at) "
        "near(me.at.x, 4, 0.7) near(me.speed.x, 0) end", 221),
    "persegue quem foge": (VAI % (-4, 0, 0, 0) + "solid(v(0, 1, 0), v(0.4, 2, 6)) state.other = hero(v(3, 0.95, 0)) "
        "state.me.goAfter = state.other state.me.goSpeed = 5",
        "state.other.speed = v(0, state.other.speed.y, if f < 100 then 2 else 0) "
        "if f == 250 then assert(me.goDone) assert(vector.magnitude(me.at - state.other.at) < 1) end", 251),
    "espera na porta fechada e passa quando abre": (VAI % (-4, 0, 4, 0) +
        "state.other = solid(v(0, 1, 0), v(0.4, 2, 200))",
        "if f == 100 then assert(me.goBlocked and me.at.x < -0.4, me.at) state.other:destroy() end "
        "if f == 200 then assert(me.goDone, me.at) end", 201),
    "dois de frente se desviam": (VAI % (-5, 0, 5, 0) + "state.other = hero(v(5, 0.95, 0)) state.other:add('travel') "
        "state.other.goTo, state.other.goSpeed = v(-5, 1, 0), 4",
        "state.tally = math.max(state.tally, math.abs(me.at.z)) if f == 200 then "
        "assert(me.goDone and state.other.goDone, `{me.at} {state.other.at}`) assert(state.tally > 0.25) end", 201),
}
EM_FILA = {
    "oito em um corredor de um, atrás de um lento": ("""solid(v(-10, 1, -0.7), v(44, 2, 0.4)) solid(v(-10, 1, 0.7), v(44, 2, 0.4))
for i = 1, 8 do local it = hero(v(-12.5 - i * 0.9, 0.95, 0)) it:add("travel")
it.goTo, it.goSpeed, it.goNear = v(16, 1, 0), if i == 1 then 1.5 else 3.5, 0.5 end""", """
for _, it in each("travel") do
if f < 900 then assert(math.abs(it.at.z) < 0.06, "empurrou para a parede") end
if f > 1450 then assert(it.goDone and it.at.x > 9 and vector.magnitude(it.speed * v(1, 0, 1)) < 0.01, `{it.at}`) end end""", 1500),
}
# Um corredor de um, de x = -8 a 8. Fora dele, o chão é aberto.
CORREDOR = """solid(v(0, 1, -0.7), v(16, 2, 0.4)) solid(v(0, 1, 0.7), v(16, 2, 0.4))
local function goer(x, to, pace) local it = hero(v(x, 0.95, 0)) it:add("travel")
it.goTo, it.goSpeed, it.goNear = v(to, 1, 0), pace or 3, 0.5 return it end
"""
DE_FRENTE = {
    "um recua e os dois chegam": (CORREDOR + "goer(-10, 11) goer(12, -11)", """
for _, it in each("travel") do assert(it.at.y > 0.8 and math.abs(it.at.z) < 3)
if f == 1200 then assert(it.goDone, `{it.at}`) end end""", 1201),
    "usa o vão da parede": ("""solid(v(0, 1, -0.7), v(16, 2, 0.4)) solid(v(-4.4, 1, 0.7), v(7.2, 2, 0.4)) solid(v(4.4, 1, 0.7), v(7.2, 2, 0.4))
solid(v(0, 1, 1.9), v(2, 2, 0.4)) solid(v(-0.9, 1, 1.3), v(0.2, 2, 0.8)) solid(v(0.9, 1, 1.3), v(0.2, 2, 0.8))
for _, p in { { -10, 11 }, { 11, -11 } } do local it = hero(v(p[1], 0.95, 0)) it:add("travel") it.goTo, it.goSpeed, it.goNear = v(p[2], 1, 0), 3, 0.5 end""", """
for _, it in each("travel") do state.tally = math.max(state.tally, it.at.z)
if f == 700 then assert(it.goDone, `{it.at}`) assert(state.tally > 0.6, state.tally) end end""", 701),
    "dois grupos de três": (CORREDOR + "for i = 0, 2 do goer(-10 - i, 14) goer(12 + i, -14) end", """
if f == 2400 then for _, it in each("travel") do assert(it.goDone or math.abs(it.at.x) > 9, `{it.at} {it.goTo}`) end end""", 2401),
    "na ponte, ninguém cai": ("""solid(v(-12, 4, 0), v(8, 1, 8)) solid(v(12, 4, 0), v(8, 1, 8)) solid(v(0, 4, 0), v(16, 1, 0.9))
for _, p in { { -10, 12 }, { 11, -12 } } do local it = hero(v(p[1], 5.45, 0)) it:add("travel") it.goTo, it.goSpeed, it.goNear = v(p[2], 5, 0), 3, 0.5 end""", """
for _, it in each("travel") do assert(it.at.y > 5, `caiu {it.at}`) if f == 1200 then assert(it.goDone, `{it.at}`) end end""", 1201),
}
ANDANDO = {
    "salta de laje em laje": (VAI % (-6, 0, 9, 0) + "state.me.goTo, state.me.goJump = v(9, 4, 0), 2 "
        "solid(v(0, 1.4, 0), v(4, 0.2, 10), { oneWay = true }) solid(v(4, 2.8, 0), v(3, 0.2, 10)) "
        "solid(v(9, 2.8, 0), v(3, 0.2, 10))",
        "if f == 400 then assert(me.goDone, me.at) near(me.at.y, 3.8, 0.05) end", 401),
    "deixa-se cair": (VAI % (0, 0, 8, 0) + "state.me.at = v(0, 4, 0) state.me.goDrop = 3.5 solid(v(0, 2.5, 0), v(4, 1, 10))",
        "if f == 220 then assert(me.goDone, me.at) near(me.at.y, 0.9, 0.05) end", 221),
    "voa em volta": ("solid(v(0, 2, 0), v(0.4, 4, 10)) state.me = spawn('body', 'travel', { kind = 'moved', shape = "
        "'sphere', size = v(0.6, 0, 0), flat = true, at = v(-3, 1.5, 0), goTo = v(3, 1.5, 0) })",
        "if f == 330 then assert(me.goDone, me.at) end", 331),
}


class Caminhos(ComCenas):
    def test_em_3d(self):
        self.provas(EM_3D, planos=("false",))

    def test_quem_anda_sozinho(self):
        self.provas(ANDANDO_3D, planos=("false",))
        # A partida continua igual de qualquer foto: o caminho sai só da cena.
        jogo = self.pasta / "false1"
        inteira = resumos(jogo, "--steps", 251, "--photos", self.pasta)
        self.assertEqual(diferencas(range(0, 251, 19), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", 251)), [])

    def test_voa_em_3d(self):
        self.provas(VOANDO, planos=("false",))

    def test_barcas_e_elevadores(self):
        self.provas(BARCAS)
        jogo = self.pasta / "false2"
        inteira = resumos(jogo, "--steps", 501, "--photos", self.pasta)
        self.assertEqual(diferencas(range(0, 501, 37), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", 501)), [])

    def test_fila_no_corredor(self):
        self.provas(EM_FILA, planos=("false",))

    def test_de_frente_no_corredor(self):
        self.provas(DE_FRENTE, planos=("false",))
        jogo = self.pasta / "false2"
        inteira = resumos(jogo, "--steps", 601, "--photos", self.pasta)
        self.assertEqual(diferencas(range(0, 601, 43), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", 601)), [])

    def test_quem_salta_e_voa(self):
        self.provas(ANDANDO)

    def test_nos_dois(self):
        self.provas(NOS_DOIS)


if __name__ == "__main__":
    unittest.main()
