"""Formas, buscas, grupos e juntas da física, em cenas curtas."""
import unittest

from cenas import ComCenas
from malhas import malha

# Uma mesa de tampo fundo no meio: o casco a tampa, a malha não.
TIGELA = malha([(-1, 1, -1), (1, 1, -1), (1, 1, 1), (-1, 1, 1), (0, 0, 0)],
               [(0, 4, 1), (1, 4, 2), (2, 4, 3), (3, 4, 0)])

FORMAS = {
    "o cilindro para de pé": (
        "state.me = thing(v(0, 1.5, 0), { shape = 'cylinder', size = v(1, 2, 0) })",
        "if f > 100 then near(me.at.y, 1) near(vector.magnitude(me.turn), 0) end", 160),
    "o cilindro deitado rola": (
        "state.me = thing(v(0, 0.55, 0), { shape = 'cylinder', size = v(1, 2, 0), turn = v(math.pi / 2, 0, "
        "0), speed = v(3, 0, 0) })",
        "if f == 100 then assert(me.at.x > 3, tostring(me.at)) near(me.at.y, 0.5) end", 101),
    "a bola desce a rampa": (
        "solid(v(0, 1, 0), v(4, 2, 8), { shape = 'ramp' }) state.me = thing(v(1, 2.5, 0), { shape = "
        "'sphere' })",
        "if f == 150 then assert(me.at.x < -2, tostring(me.at)) end", 151),
    "o casco é tampado": (
        "solid(v(0, 0, 0), v(2, 2, 2), { shape = 'hull', solid = 'tigela.glb' }) "
        "state.me = thing(v(0, 4, 0), { shape = 'sphere' })",
        "if f == 150 then near(me.at.y, 2.5) end", 151),
    "a malha é funda": (
        "solid(v(0, 0, 0), v(2, 2, 2), { shape = 'mesh', solid = 'tigela.glb' }) "
        "state.me = thing(v(0.3, 4, 0), { shape = 'sphere' })",
        "if f == 400 then assert(me.at.y < 1.2 and me.at.y > 0.4, tostring(me.at)) near(me.at.x, 0, 0.3) "
        "end", 401),
    "um casco cai e para": (
        "state.me = thing(v(0, 3, 0), { shape = 'hull', solid = 'tigela.glb', turn = v(0, 0, 0.3) })",
        "if f == 400 then assert(me.turn.z > 0.6, tostring(me.turn)) near(vector.magnitude(me.speed), 0) "
        "end", 401),
    "quem cai depressa para na laje": (  # de pé, parado, girando e em vários instantes do passo
        "for n = 1, 60 do solid(v(n * 40, -0.05, 0), v(4, 0.1, 4), { oneWay = true, turn = v(0, 0, (n % 3) * 0.12) }) "
        "thing(v(n * 40, 8 + (n % 7) * 0.31, 0), { shape = if n % 2 == 0 then 'sphere' else 'box', "
        "size = v(0.3, 0.3, 0.3), speed = v(0, -5 - (n % 11) * 9, 0), spin = v(0, 0, n % 5 * 4) }) end",
        "if f == 70 then for _, body in each('body') do "
        "assert(body.at.y > -0.6 or math.abs((body.at.x + 20) % 40 - 20) > 1.8, `{body.at}`) end end", 71),
    "bala não atravessa parede fina": (
        "solid(v(5, 2, 0), v(0.05, 4, 10)) state.me = thing(v(0, 2, 0), { shape = 'sphere', size = v(0.1, "
        "0, 0), "
        "speed = v(300, 0, 0) })",
        "assert(me.at.x < 5, tostring(me.at))", 60),
    "caixa pousa na mão única e passa por baixo": (
        "state.other = solid(v(0, 2, 0), v(4, 0.2, 4), { oneWay = true }) "
        "state.me = thing(v(-1, 0.5, 0), { speed = v(0, 9, 0) }) state.third = thing(v(1, 4, 0))",
        "if f == 20 then assert(me.at.y > 2, tostring(me.at)) end if f == 200 then near(me.at.y, 2.6) "
        "near(state.third.at.y, 2.6) end",
        201),
    "grupos se ignoram": (
        "state.other = solid(v(0, 2, 0), v(4, 0.2, 4), { group = 'cloud' }) "
        "state.me = thing(v(-1, 4, 0), { ignores = 'cloud smoke' }) state.third = thing(v(1, 4, 0), { "
        "ignores = 'smoke' })",
        "if f == 100 then near(me.at.y, 0.5) near(state.third.at.y, 2.6) state.other.group = 'smoke' end "
        "if f == 101 then for _, hit in hits() do assert(hit.first ~= me and hit.second ~= me) end end "
        "if f == 200 then near(state.third.at.y, 0.5) end", 201),
}

BUSCAS = {
    "o raio acha o primeiro": (
        "state.other = solid(v(3, 1, 0), v(1, 2, 2)) state.third = solid(v(6, 1, 0), v(1, 2, 2))",
        "local hit = physics.cast(v(0, 1, 0), v(10, 1, 0)) assert(hit and hit.entity == state.other) "
        "near(hit.distance, 2.5, 1e-4) near(hit.at.x, 2.5, 1e-4) near(hit.normal.x, -1, 1e-4) "
        "assert(physics.cast(v(0, 1, 0), v(2.4, 1, 0)) == nil) "
        "hit = physics.cast(v(0, 1, 0), v(10, 1, 0), { skip = state.other }) assert(hit.entity == "
        "state.third) "
        "local all = physics.castAll(v(0, 1, 0), v(10, 1, 0)) assert(#all == 2 and all[2].entity == "
        "state.third) "
        "near(all[2].distance, 5.5, 1e-4)", 3),
    "a busca vale antes do primeiro passo": (
        "state.other = solid(v(3, 1, 0), v(1, 2, 2)) "
        "assert(physics.cast(v(0, 1, 0), v(10, 1, 0)).entity == state.other) "
        "state.third = solid(v(1, 1, 0), v(1, 2, 2)) "
        "assert(physics.cast(v(0, 1, 0), v(10, 1, 0)).entity == state.third)", "", 2),
    "a bola varrida é gorda": (
        "state.other = solid(v(3, 1, 0), v(1, 2, 2))",
        "assert(physics.cast(v(0, 2.3, 0), v(10, 2.3, 0)) == nil) "
        "local hit = physics.cast(v(0, 2.3, 0), v(10, 2.3, 0), { radius = 0.5 }) "
        "assert(hit.entity == state.other) near(hit.at.x, 2.5, 0.05) near(hit.at.y, 2, 0.02) "
        "near(hit.distance, 2.1, 0.03)",
        3),
    "grupo e fantasma": (
        "state.other = solid(v(3, 1, 0), v(1, 2, 2), { group = 'wall' }) "
        "state.third = solid(v(1, 1, 0), v(1, 2, 2), { ghost = true, group = 'coin' })",
        "local a, b = v(-3, 1, 0), v(10, 1, 0) assert(physics.cast(a, b).entity == state.other) "
        "assert(physics.cast(a, b, { ghosts = true }).entity == state.third) "
        "assert(physics.cast(a, b, { ghosts = true, group = 'wall' }).entity == state.other) "
        "assert(physics.cast(a, b, { group = 'door' }) == nil) "
        "assert(#physics.touching(v(2, 1, 0), { size = v(3, 1, 1), ghosts = true }) == 2)", 3),
    "dentro de uma área": (
        "state.other = solid(v(3, 1, 0), v(1, 1, 1)) state.third = solid(v(3, 3, 0), v(1, 1, 1))",
        "local ball = physics.touching(v(3, 2, 0), { radius = 0.6 }) assert(#ball == 2 and ball[1] == "
        "state.other) "
        "assert(#physics.touching(v(3, 2, 0), { radius = 0.4 }) == 0) "
        "assert(#physics.touching(v(4.1, 1, 0), { size = v(1, 0.2, 0.2) }) == 0) "
        "assert(#physics.touching(v(4.1, 1, 0), { size = v(1.3, 0.2, 0.2) }) == 1) "
        "assert(#physics.touching(v(4.1, 1, 0), { size = v(1, 1.6, 0.2), turn = v(0, 0, math.pi / 2) }) == "
        "1) "
        "assert(#physics.touching(v(3, 2, 0), { radius = 0.6, skip = state.other }) == 1)", 3),
    "empate fica com o mais antigo": (
        "state.other = solid(v(3, 1, 0), v(1, 2, 2)) state.third = solid(v(3, 1, 0), v(1, 2, 2))",
        "assert(physics.cast(v(0, 1, 0), v(10, 1, 0)).entity == state.other) "
        "assert(physics.cast(v(0, 1, 0), v(10, 1, 0), { radius = 0.2 }).entity == state.other)", 3),
    "a busca acompanha quem anda": (
        "state.me = spawn('body', { kind = 'moved', at = v(0, 1, 0), speed = v(6, 0, 0) })",
        "local hit = physics.cast(v(-5, 1, 0), v(50, 1, 0)) near(hit.distance, me.at.x + 4.5, 1e-3)", 120),
}

JUNTAS = {
    "o pino segura": (
        "state.other = solid(v(0, 6, 0), v(0.2, 0.2, 0.2)) state.me = thing(v(2, 6, 0)) "
        "spawn('joint', { from = state.other, to = state.me, toPin = v(-2, 0, 0) })",
        "near(vector.magnitude(me.at - state.other.at), 2) if f == 45 then assert(me.at.y < 5, "
        "tostring(me.at)) end", 300),
    "a solda não dobra": (
        "state.me = thing(v(0, 3, 0)) state.other = thing(v(1.5, 3, 0)) "
        "spawn('joint', { link = 'weld', from = state.me, to = state.other, fromPin = v(0.75, 0, 0), toPin "
        "= v(-0.75, 0, 0) })",
        "near(vector.magnitude(me.at - state.other.at), 1.5) if f == 200 then near(me.at.y, 0.5) "
        "near(state.other.at.y, 0.5) end",
        201),
    "a corda estica até o fim": (
        "state.other = solid(v(0, 6, 0), v(0.2, 0.2, 0.2)) state.me = thing(v(0, 5, 0)) "
        "spawn('joint', { link = 'rope', from = state.other, to = state.me, slack = 3 })",
        "if f == 20 then assert(me.at.y < 4.6, tostring(me.at)) end assert(me.at.y > 2.9, tostring(me.at)) "
        "if f == 400 then near(me.at.y, 3) end",
        401),
    "o trilho corre até o fim": (
        "state.other = solid(v(0, 6, 0), v(0.2, 0.2, 0.2)) state.me = thing(v(0, 6, 0), { speed = v(3, 0, "
        "0) }) "
        "spawn('joint', { link = 'slide', from = state.other, to = state.me, fromAxis = v(1, 0, 0), toAxis "
        "= v(1, 0, 0), slack = 2 })",
        "near(me.at.y, 6) assert(me.at.x < 2.05, tostring(me.at)) if f == 30 then near(me.at.x, 1.5, 0.05) "
        "end", 200),
    "o trilho tem motor": (
        "state.other = solid(v(0, 6, 0), v(0.2, 0.2, 0.2)) state.me = thing(v(0, 6, 0)) "
        "spawn('joint', { link = 'slide', from = state.other, to = state.me, slack = 2, strength = 500, "
        "bend = v(1.2, 0, 0) })",
        "if f == 200 then near(me.at.y, 7.2, 0.05) near(me.at.x, 0) end", 201),
    "o motor do cone em x": (
        "state.other = solid(v(0, 6, 0), v(0.2, 0.2, 0.2)) state.me = thing(v(1, 6, 0)) "
        "spawn('joint', { link = 'cone', from = state.other, to = state.me, toPin = v(-1, 0, 0), "
        "fromAxis = v(1, 0, 0), toAxis = v(1, 0, 0), swing = 1, twist = 1, strength = 5000, stiffness = 6, "
        "bend = v(0, 0, 0.5) })",
        "if f == 200 then near(me.turn.z, 0.5, 0.05) end", 201),
    "o motor do cone em y": (
        "state.other = solid(v(0, 6, 0), v(0.2, 0.2, 0.2)) state.me = thing(v(1, 6, 0)) "
        "spawn('joint', { link = 'cone', from = state.other, to = state.me, toPin = v(-1, 0, 0), "
        "fromAxis = v(0, 1, 0), toAxis = v(0, 1, 0), swing = 1, twist = 1, strength = 5000, stiffness = 6, "
        "bend = v(0, 0, 0.5) })",
        "if f == 200 then near(me.turn.z, 0.5, 0.05) end", 201),
    "o motor do cone em z": (
        "state.other = solid(v(0, 6, 0), v(0.2, 0.2, 0.2)) state.me = thing(v(1, 6, 0)) "
        "spawn('joint', { link = 'cone', from = state.other, to = state.me, toPin = v(-1, 0, 0), "
        "fromAxis = v(0, 0, 1), toAxis = v(0, 0, 1), swing = 1, twist = 1, strength = 5000, stiffness = 6, "
        "bend = v(0, 0, 0.5) })",
        "if f == 200 then near(me.turn.z, 0.5, 0.05) end", 201),
    "o pino da rampa fica onde foi posto": (  # o meio da massa de uma rampa não é o meio dela
        "state.other = solid(v(0, 6, 0), v(0.2, 0.2, 0.2)) state.me = thing(v(0, 5, 0), { shape = 'ramp' }) "
        "spawn('joint', { from = state.other, to = state.me, toPin = v(0, 1, 0) })",
        "near(vector.magnitude(me.at - state.other.at), 1)", 200),
}


class Corpos(ComCenas):
    def test_formas(self):
        self.provas(FORMAS, {"tigela.glb": TIGELA})

    def test_buscas(self):
        self.provas(BUSCAS)

    def test_juntas(self):
        self.provas(JUNTAS)


if __name__ == "__main__":
    unittest.main()
