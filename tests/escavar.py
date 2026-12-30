"""O mundo que muda: blocos trocados e chão cavado, na física, nos caminhos, na foto e nas fronteiras."""
import unittest

from blocos import ARQUIVOS as MAPAS
from cenas import ComCenas
from partida import diferenca, diferencas, resumos
from terreno import ARQUIVOS as TERRENOS, alturas, terreno

TERRENOS = {
    **TERRENOS,
    "morro.png": alturas(65, 33, lambda x, z: 0.25 + 0.7 * max(0, 1 - ((x - 32) / 16) ** 2) ** 2),
    "morro.terrain.luau": terreno("morro"),
    "furado.terrain.luau": terreno("morro", "caves = { { vector.create(12, 3, 16), vector.create(52, 3, 16), radius = 2.2 } },"),
}

ABRE = "state.me = spawn('carve', { at = v(0, 10, 0), carveFile = '%s' }) "

BLOCOS = {
    "quem está em cima cai no buraco": (
        ABRE % "reto.map.luau" + "state.other = hero(v(20.5, 12.95, 0))", """
if f == 30 then near(state.other.at.y, 12.9) for y = 10.5, 11.5 do carve.set(me, v(20.5, y, 0), '.') end end
if f == 31 then assert(carve.get(me, v(20.5, 11.5, 0)) == '.' and carve.get(me, v(21.5, 11.5, 0)) == '#') end
if f == 160 then near(state.other.at.y, 0.9) end""", 161),
    "o bloco posto segura, na emenda dos pedaços": (
        ABRE % "reto.map.luau" + "for x = 14, 18 do carve.set(state.me, v(x + 0.5, 12.5, 0), '#') end state.other = hero(v(14.5, 14.5, 0))", """
if f > 30 then assert(state.other.grounded, `{state.other.at}`) near(state.other.at.y, 13.9) go = nil end
state.other.speed = v(if f > 30 and f < 80 then 4 else 0, state.other.speed.y, 0)
if f == 90 then assert(state.other.at.x > 17.5, `{state.other.at}`) end""", 91),
    "posta e tirada, a laje segura quem vem de cima": (
        ABRE % "lajes.map.luau" + "carve.set(state.me, v(1.5, 14.5, 0), '=') state.other = hero(v(1.5, 16.5, 0))", """
if f == 40 then near(state.other.at.y, 15.9) carve.set(me, v(1.5, 14.5, 0), '.') end
if f == 100 then near(state.other.at.y, 11.9) end""", 101),
    "o mapa cresce para fora do arquivo": (
        ABRE % "reto.map.luau" + "for x = -30, -1 do carve.set(state.me, v(x + 0.5, 11.5, 0), '#') end "
        "carve.set(state.me, v(3.5, 40.5, 0), '#') carve.set(state.me, v(-9.5, 11.5, 0), '.') "
        "carve.set(state.me, v(3.5, 9.5, 0), '#') state.other = hero(v(8, 13.5, 0))", """
if f == 1 then for x = -30, -1 do local want = if x == -10 then '.' else '#' assert(carve.get(me, v(x + 0.5, 11.5, 0)) == want, x) end
assert(carve.get(me, v(3.5, 40.5, 0)) == '#' and carve.get(me, v(3.5, 41.5, 0)) == '.' and carve.get(me, v(3.5, 9.5, 0)) == '#')
near(physics.cast(v(3.5, 60, 0), v(3.5, 5, 0)).at.y, 41) carve.set(me, v(-9.5, 11.5, 0), '#') end
if f > 30 and f < 200 then assert(state.other.grounded, `{state.other.at}`) near(state.other.at.y, 12.9) end
state.other.speed = v(if f > 30 then -8 else 0, state.other.speed.y, 0)
if f == 199 then assert(state.other.at.x < -13, state.other.at.x) end""", 200),
    "a parede aberta abre caminho": (
        "solid(v(0, 9.5, 0), v(60, 1, 60)) " + ABRE % "piso.map.luau", """
local _, whole = physics.way(v(1, 12, 2), v(7, 14, 2), { radius = 0.3 })
if f == 1 then assert(whole) for z = 0, 3 do carve.set(me, v(3.5, 11.5, z + 0.5), '#') end end
if f == 3 then assert(not whole, "ainda aberto") carve.set(me, v(3.5, 11.5, 2.5), '.') end
if f == 5 then assert(whole, "ainda fechado") end""", 6),
    "virado e levado junto": (
        ABRE % "reto.map.luau" + "state.me.turn = v(0, math.pi / 2, 0) state.me.at = v(5, 10, 0)", """
if f == 1 then assert(carve.get(me, v(5, 11.5, -10.5)) == '#') carve.set(me, v(5, 11.5, -10.5), '.') end
if f == 3 then local hit = physics.cast(v(5, 20, -10.5), v(5, 0, -10.5)) near(hit.at.y, 11) me.at = v(5, 12, 0) end
if f == 5 then local hit = physics.cast(v(5, 20, -10.5), v(5, 0, -10.5)) near(hit.at.y, 13) me:destroy() end
if f == 7 then local hit = physics.cast(v(5, 20, -4), v(5, 0, -4)) near(hit.at.y, 0) assert(#each("chunk") == 0) end""", 8),
}

CHAO = {
    "afunda e levanta na medida pedida": (
        ABRE % "ondas.terrain.luau", """
local function high(x, z) return physics.cast(v(x + 0.001, 40, z), v(x + 0.001, 5, z)).at.y end
if f == 1 then state.far = v(high(32, 16), high(32, 23), high(40, 16)) carve.dig(me, v(32, 0, 16), 6, 2) end
if f == 3 then near(high(32, 16), state.far.x - 2, 0.05) near(high(32, 23), state.far.y, 0.02) near(high(40, 16), state.far.z, 0.02)
carve.dig(me, v(32, 0, 16), 6, -3) end
if f == 5 then near(high(32, 16), state.far.x + 1, 0.05) end""", 6),
    "não há degrau entre os pedaços": (
        ABRE % "ondas.terrain.luau" + "carve.dig(state.me, v(32, 0, 16), 8, 3) state.other = hero(v(24, 16, 16))", """
state.other.speed = v(4, state.other.speed.y, 0) if f > 40 and f < 260 then
assert(state.other.grounded, `voou em {state.other.at}`) local here = physics.cast(state.other.at - v(0, 0.95, 0), state.other.at - v(0, 3, 0), { skip = state.other })
near(state.other.speed.x, 4, 0.2) end""", 260),
    "cavar sempre para no fundo": (
        ABRE % "largo.terrain.luau", "carve.dig(me, v(30, 0, 16), 5, 1) if f == 60 then "
        "near(physics.cast(v(30, 40, 16), v(30, -30, 16)).at.y, -8, 0.05) end", 61),
    "um túnel atravessa o morro": (
        ABRE % "morro.terrain.luau" + "carve.bore(state.me, v(12, 13, 16), v(52, 13, 16), 2.2) state.other = hero(v(8, 13, 16))", """
state.other.speed = v(4, state.other.speed.y, 0)
if f == 2 then local _, whole = physics.way(v(8, 13, 16), v(56, 13, 16), { radius = 0.3 }) assert(whole, "o caminho não acha o túnel") end
if f > 60 and state.other.at.x < 56 then assert(state.other.grounded, `voou em {state.other.at}`) assert(state.other.at.y < 14, state.other.at.y) end
if f == 420 then local top = physics.cast(state.other.at + v(0, 1, 0), state.other.at + v(0, 9, 0), { skip = state.other })
assert(top and top.normal.y < 0, "sem teto") end
if f == 720 then assert(state.other.at.x > 52, state.other.at.x) end""", 721),
    "a boca abre para baixo e o poço para no fundo": (
        ABRE % "largo.terrain.luau" + "carve.bore(state.me, v(30, 14, 16), v(30, 6, 16), 3) state.other = hero(v(30, 14, 16))",
        "if f == 120 then assert(state.other.at.y < 6 and state.other.at.y > 2 and state.other.grounded, state.other.at.y) end", 121),
    "a caverna do arquivo já vem aberta, sem carve": (
        "solid(v(0, 10, 0), v(1, 1, 1), { shape = 'mesh', solid = 'furado.terrain.luau' }) state.other = hero(v(30, 13, 16))",
        "if f == 90 then assert(state.other.grounded and state.other.at.y < 13.5, state.other.at.y) "
        "local hit = physics.cast(v(30, 40, 16), v(30, 5, 16)) assert(hit.at.y > 15, hit.at.y) end", 91),
}


class Escavar(ComCenas):
    def test_blocos(self):
        self.provas(BLOCOS, MAPAS, planos=("false",))

    def test_terreno(self):
        self.provas(CHAO, TERRENOS, planos=("false",))

    def test_textos_que_ninguem_usa_dao_lugar_a_outros(self):
        # Cento e trinta mil textos diferentes, o dobro do que cabe de uma vez.
        self.provas({"textos": ("state.other = thing(v(0, 50, 0), { kind = 'fixed', group = 'fica' })",
                                "for i = 1, 100 do state.other.solid = `{f} {i}` end assert(state.other.group == 'fica')", 1300)},
                    planos=("false",))
        jogo = self.pasta / "false0"
        inteira = resumos(jogo, "--steps", 1300, "--photos", self.pasta)
        self.assertEqual(diferencas((590, 598, 601, 1190), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", 1300)), [])

    def test_continua_igual_de_qualquer_foto(self):
        self.provas({"cava e quebra": (
            ABRE % "ondas.terrain.luau" + "state.other = spawn('carve', { at = v(0, 14, 40), carveFile = 'reto.map.luau' }) "
            "for i = 1, 20 do thing(v(i * 2, 20, if i % 2 == 0 then 16 else 40)) end",
            """if f % 7 == 3 then carve.dig(me, v(random() * 60, 0, random() * 30), 5, 1.5) end
if f % 40 == 9 then local a = v(random() * 60, 9 + random() * 4, random() * 30) carve.bore(me, a, a + v(random() * 9, 2, 3), 1.5) end
if f % 5 == 2 then carve.set(state.other, v(random() * 80 - 20, 15.5 + math.floor(random() * 3), 40), if random() < 0.7 then '.' else '#') end""", 240)},
            {**MAPAS, **TERRENOS}, planos=("false",))
        jogo = self.pasta / "false0"
        inteira = resumos(jogo, "--steps", 240, "--photos", self.pasta)
        self.assertEqual(diferencas(range(0, 240, 23), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", 240)), [])


if __name__ == "__main__":
    unittest.main()
