"""O personagem que anda (walker): chão, degrau, rampa, parede, plataforma, pulo e empurrão."""
import unittest

from cenas import ComCenas
from malhas import malha

# Um chão de 20 m em quadrados de meio metro, cada um com dois triângulos.
CHAO = malha([(i / 2 - 10, 0, j / 2 - 10) for j in range(41) for i in range(41)],
             [face for j in range(40) for i in range(40) for a in [j * 41 + i]
              for face in ((a, a + 41, a + 1), (a + 1, a + 41, a + 42))])

CASOS = {
    "não atravessa outro personagem": (
        "state.me = hero(v(0, 0.95, 0)) state.other = hero(v(3, 0.95, 0))",
        "if f > 80 then near(me.at.x, 2.4, 0.05) near(state.other.at.x, 3) assert(me.grounded) end go(5)", 120),
    "anda em malha sem tropeçar": (
        "solid(v(0, 1, 0), v(1, 1, 1), { shape = 'mesh', solid = 'chão.glb' }) state.me = hero(v(-9, 2, 0))",
        "if f > 20 then near(me.at.y, 1.9) near(me.speed.x, 8) assert(me.grounded) end go(8)", 120),
    "fica parado": (
        "state.me = hero(v(0, 1.2, 0))",
        "if f > 60 then assert(me.grounded, 'sem chao') near(me.at.y, 0.9) near(me.speed.y, 0, 1e-6) "
        "near(me.at.x, 0, 0.001) assert(me.ground:alive() and me.offGround == 0) end", 120),
    "anda na velocidade pedida": (
        "state.me = hero(v(0, 0.95, 0))",
        "if f == 60 then state.tally = me.at.x end if f > 60 then near(me.speed.x, 5, 1e-3) "
        "assert(me.grounded) end if f == 120 then near(me.at.x-state.tally, 5) end go(5)", 121),
    "para na parede": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(3, 1, 0), v(1, 4, 10))",
        "if f > 90 then near(me.at.x, 2.2, 0.04) near(me.speed.x, 0, 0.02) assert(me.grounded) end go(5)",
        121),
    "sobe degrau baixo": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(5, 0.125, 0), v(4, 0.25, 10))",
        "if f == 60 then near(me.at.y, 1.15, 0.04) assert(me.grounded) end if f > 20 then "
        "assert(me.speed.x > 4.9, tostring(me.speed)) end go(5)", 100),
    "para em degrau alto": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(5, 0.25, 0), v(4, 0.5, 10))",
        "if f > 80 then near(me.at.x, 2.7, 0.05) near(me.at.y, 0.9) end go(5)", 100),
    "sobe escada sem perder velocidade": (
        "state.me = hero(v(0, 0.95, 0)) for i = 1, 10 do solid(v(2+i*0.3+5, i*0.2-1, 0), v(10, 2, 10)) "
        "end",
        "if f > 20 then near(me.speed.x, 5) end if f == 100 then near(me.at.y, 2.9, 0.05) end go(5)", 101),
    "sobe rampa": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(7, 2, 0), v(6.9282*1, 4, 10), { shape = 'ramp' })",
        "if f > 60 and f < 90 then assert(me.grounded, 'voou') near(me.speed.x, 4, 0.02) near(me.speed.y, 0, "
        "1e-6) end if f == 90 then assert(me.at.y > 2, tostring(me.at)) end go(4)", 91),
    "não sobe rampa íngreme": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(5, 3, 0), v(3, 6, 10), { shape = 'ramp' })",
        "if f > 90 then assert(me.at.y < 1.2, tostring(me.at)) end go(4)", 200),
    "desce rampa sem voar": (
        "state.me = hero(v(0, 5, 0)) solid(v(0, 2, 0), v(6.9282, 4, 10), { shape = 'ramp' })",
        "if f > 70 and f < 170 and me.at.x > -3 then assert(me.grounded, `voou {me.at}`) end if f > 60 then "
        "go(-3) else state.me.at = v(3, 4.8, 0) end", 171),
    "não escorrega parado na rampa": (
        "state.me = hero(v(0, 3.2, 0)) solid(v(0, 2, 0), v(6.9282, 4, 10), { shape = 'ramp' })",
        "if f == 60 then state.far = me.at end if f > 60 then near(vector.magnitude(me.at-state.far), 0, "
        "0.01) assert(me.grounded) end", 400),
    "vai com a plataforma": (
        "state.other = spawn('body', { kind = 'moved', at = v(0, 1, 0), size = v(4, 0.5, 4), speed = v(3, "
        "0, 0) }) state.me = hero(v(0, 2.2, 0))",
        "if f > 30 then near(me.at.x-state.other.at.x, 0, 0.02) near(me.speed.x, 0, 0.02) "
        "assert(me.grounded and me.ground == state.other) end state.other.speed = v(3*math.cos(f/40), 0, "
        "0) if f == 30 then me.at = v(state.other.at.x, me.at.y, 0) end", 400),
    "vai com o elevador": (
        "state.other = spawn('body', { kind = 'moved', at = v(0, 3, 0), size = v(4, 0.5, 4) }) state.me = "
        "hero(v(0, 4.2, 0))",
        "if f > 30 then near(me.at.y-state.other.at.y, 1.15, 0.04) assert(me.grounded, 'solto') end "
        "state.other.speed = v(0, 2*math.cos(f/40), 0)", 400),
    "pula na altura certa": (
        "state.me = hero(v(0, 0.95, 0))",
        "if f == 60 then go(0, 6) end if f > 61 then state.tally = math.max(state.tally, me.at.y) end if f "
        "== 70 then assert(not me.grounded) near(me.offGround, 10/60, 0.02) end if f == 160 then "
        "assert(me.grounded) near(state.tally-0.9, 36/19.62, 0.06) end", 161),
    "bate a cabeça": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(0, 3, 0), v(5, 1, 5))",
        "if f == 60 then go(0, 9) end if f == 70 then assert(me.speed.y <= 0.1, tostring(me.speed)) end "
        "if f == 130 then assert(me.grounded) end", 161),
    "atravessa a mão única por baixo": (
        "state.me = hero(v(0, 0.95, 0)) state.other = solid(v(0, 2, 0), v(5, 0.2, 5), { oneWay = true })",
        "if f == 60 then go(0, 8) end if f == 80 then assert(me.at.y > 2.2, tostring(me.at)) end if f > 150 "
        "then assert(me.grounded and me.ground == state.other) near(me.at.y, 3) end", 200),
    "empurra caixa": (
        "state.me = hero(v(0, 0.95, 0), { pushForce = 400 }) state.other = spawn('body', { at = v(2, 0.5, "
        "0), "
        "mass = 20, flat = FLAT })",
        "if f == 200 then assert(state.other.at.x > 5, state.other.at) end go(3)", 201),
    "não empurra caixa pesada": (
        "state.me = hero(v(0, 0.95, 0), { pushForce = 100 }) state.other = spawn('body', { at = v(2, 0.5, "
        "0), "
        "mass = 2000, flat = FLAT })",
        "if f == 200 then near(state.other.at.x, 2, 0.02) near(me.at.x, 1.2, 0.05) end go(3)", 201),
    "atravessa grupo ignorado": (
        "state.me = hero(v(0, 0.95, 0), { ignores = 'mist fog' }) solid(v(3, 1, 0), v(1, 4, 10), { group "
        "= 'fog' })",
        "if f == 100 then near(me.at.x, 100*5/60, 0.2) end go(5)", 101),
    "não tropeça em emendas": (
        "state.me = hero(v(0, 1.95, 0)) for i = -2, 40 do solid(v(i, 0.5, 0), v(1, 1, 1)) end",
        "if f > 20 then assert(me.grounded and me.speed.x > 7.99, `tropecou {me.at} {me.speed}`) "
        "near(me.at.y, 1.9) end go(8)", 200),
    "não voa em rampa depressa": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(25, 10, 0), v(34.64, 20, 10), { shape = 'ramp' })",
        "if f > 40 and f < 100 then assert(me.grounded, 'voou') near(me.speed.x, 20, 0.02) end go(20)", 101),
    "cai da beirada": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(-3, 2, 0), v(6, 4, 10)) state.me.at = v(-1, 4.9, 0)",
        "if f == 200 then near(me.at.y, 0.9, 0.02) assert(me.grounded) end go(f < 80 and 1 or 0)", 201),
    "passa por vão baixo": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(6, 2.4, 0), v(6, 1, 10)) for i = 0, 3 do solid(v(5+i, "
        "0.02, 0), v(0.3, 0.04, 10)) end",
        "if f == 150 then assert(me.at.x > 11.8, tostring(me.at)) end go(5)", 151),
    "para no canto": (
        "state.me = hero(v(0, 0.95, 0)) solid(v(3, 1, 0), v(1, 4, 30)) solid(v(0, 1, 3), v(30, 4, 1))",
        "if f > 120 then near(me.at.x, 2.2, 0.04) assert(me.grounded) near(me.speed.x, 0, 0.05) end local s "
        "= me.speed me.speed = v(5, s.y, FLAT and 0 or 5)", 200),
    "desliza na parede": (
        "state.me = hero(v(0, 0.95, 0)) local w = solid(v(4, 1, 0), v(1, 4, 60)) w.turn = v(0, math.pi/4, "
        "0)",
        "if f == 150 and not FLAT then assert(me.at.z < -3 or me.at.z > 3, tostring(me.at)) "
        "assert(me.grounded) end go(5)", 151),
    "conta cada toque uma vez": (
        "state.me = hero(v(0, 3, 0)) state.third = spawn('body', { kind = 'fixed', ghost = true, at = "
        "v(3, 1, 0) }) state.other = solid(v(6, 1, 0), v(1, 4, 10))",
        "for _, h in hits() do state.tally+=1 end if f == 200 then assert(state.tally == 3, state.tally) "
        "end if f > 100 then go(5) end", 201),
}


class Personagem(ComCenas):
    def test_casos(self):
        self.provas(CASOS, {"chão.glb": CHAO})


if __name__ == "__main__":
    unittest.main()
