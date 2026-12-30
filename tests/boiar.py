"""O que boia: até onde afunda, como se vira, a correnteza, as ondas e o que as regras leem da água."""
import unittest

from cenas import COMPONENTES, REGRAS, ComCenas
from malhas import malha
from partida import JOGOS, roda

TANQUE = "local pool = spawn('pool', { at = v(0, 3, 0), poolSize = v(40, 3, 8), poolWaves = 0 }) "


def boia(resto, passo, quadros, tanque=""):
    return TANQUE + tanque + resto, passo, quadros


BOIAR = {
    "a caixa fica com a parte pedida na água": boia(
        "state.me = thing(v(0, 4, 0), { size = v(1, 0.5, 1) }) state.me:add('buoy') state.me.buoyRest = 0.3",
        "if f == 600 then near(me.at.y, 3 - 0.5 * 0.3 + 0.25) near(me.buoyWet, 0.3) near(vector.magnitude(me.speed), 0) end", 601),
    "a bola também, e volta do fundo": boia(
        "state.me = spawn('buoy', { at = v(0, 0.6, 0), flat = FLAT, shape = 'sphere', size = v(1, 1, 1) })",
        "if f == 600 then near(me.at.y, 3) near(me.buoyWet, 0.5) end", 601),
    "a massa não muda até onde ela afunda": boia(
        "state.me = spawn('buoy', { at = v(0, 3, 0), flat = FLAT, mass = 900, buoyRest = 0.7 })",
        "if f == 600 then near(me.buoyWet, 0.7) end", 601),
    "acima de 1 vai ao fundo": boia(
        "state.me = spawn('buoy', { at = v(0, 4, 0), flat = FLAT, buoyRest = 1.5 })",
        "if f == 600 then near(me.at.y, 0.5) near(me.buoyWet, 1) end", 601),
    "a tábua virada se deita": boia(
        "state.me = spawn('buoy', { at = v(0, 3, 0), turn = v(0, 0, 1.2), flat = FLAT, size = v(3, 0.3, 1) })",
        "if f == 900 then near(math.sin(me.turn.z), 0, 0.05) near(me.at.y, 3) end", 901),
    "a correnteza a leva": boia(
        "pool.poolFlow = v(1, 0, 0) state.me = spawn('buoy', { at = v(-8, 3, 0), flat = FLAT })",
        "if f == 900 then near(me.speed.x, 1, 0.05) end", 901),
    "fora d'água nada a segura": boia(
        "state.me = spawn('buoy', { at = v(60, 0.5, 0), flat = FLAT })",
        "near(me.at.y, 0.5) near(me.buoyWet, 0)", 60),
    "no walker só mede": boia(
        "state.me = hero(v(0, 1, 0), {}) state.me:add('buoy')",
        "if f == 100 then near(me.at.y, 0.9) near(me.buoyWet, 1) end", 101),
    "sobe e desce com as ondas": boia(
        "pool.poolWaves = 0.4 pool.poolWaveSize = 12 pool.poolWind = v(1, 0, 0) "
        "state.me = spawn('buoy', { at = v(0, 3, 0), flat = FLAT, size = v(1, 0.4, 1) })",
        "if f > 200 then local deep = waves.depth(me.at) near(deep, 0, 0.12) state.tally = math.max(state.tally, "
        "math.abs(me.at.y - 3)) end if f == 900 then assert(state.tally > 0.15, `{state.tally}`) end", 901),
    "as regras leem a água": boia(
        "pool.poolFlow = v(0, 0, 2) spawn('waterRing', { at = v(5, 3, 0), ringHeight = 0.2 })",
        "local deep, normal, flow = waves.depth(v(0, 2, 0)) near(deep, 1, 1e-4) near(normal.y, 1, 1e-4) near(flow.z, 2, 1e-4) "
        "near(waves.depth(v(0, 5, 0)) or 0, -2, 1e-4) assert(waves.depth(v(0, 2, 5)) == nil) assert(waves.depth(v(0, -1, 0)) == nil) "
        "if f == 30 then assert(math.abs((waves.depth(v(5.62, 3, 0)) or 0)) > 0.01) end", 60),
}

# Um casco em V, com a quilha na origem: 2 m de comprimento, 1 de boca e 1 de altura.
CASCO = {"casco.glb": malha([(-1, 0, 0), (1, 0, 0), (-1, 1, -0.5), (1, 1, -0.5), (-1, 1, 0.5), (1, 1, 0.5)],
                            [(0, 1, 2), (1, 3, 2), (0, 4, 1), (1, 4, 5), (2, 3, 5), (2, 5, 4), (0, 2, 4), (1, 5, 3)])}
BARCO = "state.me = spawn('buoy', { at = v(0, 2.3, 0), flat = FLAT, shape = 'hull', solid = 'casco.glb' %s }) "
ANEIS = "local rings = #each('waterRing') state.tally = math.max(state.tally, rings) "
CASCOS = {
    # Metade do volume de um V fica nos 71% de baixo; pela caixa, seriam 50%.
    "o casco conta pelo volume dele": boia(
        BARCO % "", "if f == 900 then near(me.buoyWet, 0.5) near(waves.depth(me.at), 0.707, 0.07) end", 901),
    "furado, enche e vai ao fundo": boia(
        BARCO % ", buoyLeak = 0.2",
        "if f == 120 then assert(me.buoyFull > 0.1 and me.at.y > 2, me.buoyFull) end "
        "if f == 1500 then near(me.buoyFull, 1) assert(me.at.y < 1, me.at.y) end", 1501),
    "fora d'água, escorre": boia(
        "state.me = spawn('buoy', { at = v(60, 0.5, 0), flat = FLAT, buoyLeak = 0.5, buoyFull = 1 })",
        "if f == 60 then near(me.buoyFull, 0.5) end if f == 180 then near(me.buoyFull, 0) end", 181),
    "quem cai na água faz anéis, que somem": boia(
        "state.me = spawn('buoy', { at = v(0, 5, 0), flat = FLAT })",
        ANEIS + "for _, ring in each('waterRing') do assert(ring.ringBy == me) near(ring.at.y, 3, 0.2) end "
        "if f == 900 then assert(state.tally >= 2 and rings == 0, `{state.tally} {rings}`) end", 901),
    "e empurram quem está ao lado": boia(
        "state.me = spawn('buoy', { at = v(0, 6, 0), flat = FLAT }) state.other = spawn('buoy', { at = v(1.6, 3, 0), "
        "flat = FLAT, shape = 'sphere', size = v(0.2, 0.2, 0.2), buoyWaves = 0 })",
        "if f > 40 then state.tally = math.max(state.tally, math.abs(state.other.at.y - 3)) end "
        "if f == 300 then assert(state.tally > 0.015, state.tally) end", 301),
    "com buoyWaves = 0, nenhum": boia(
        "state.me = spawn('buoy', { at = v(0, 5, 0), flat = FLAT, buoyWaves = 0 })", ANEIS + "assert(rings == 0)", 200),
    "parado, a água fica lisa": boia(
        "state.me = spawn('buoy', { at = v(0, 3, 0), flat = FLAT })", ANEIS + "if f > 300 then assert(rings == 0) end", 600),
}

# As mesmas ondas de mar, com a quebra irregular e duas ondulações que as cruzam.
CRUZADO = """state.me = spawn('wave', { at = v(0, 0, -30), waveAge = 2, peelRagged = 2, turn = v(0, 0.4, 0) })
spawn('swell', { swellHigh = 1, swellLong = 16, swellTurn = 1.9 }) spawn('swell', { swellHigh = 0.4, swellLong = 7, swellTurn = -1 })
for i = 1, 6 do spawn('buoy', { shape = 'sphere', size = v(0.4, 0.4, 0.4), at = v(i * 4 - 14, 0.5, 20) }) end """
MAR_CRUZADO = {
    "a ondulação leva quem boia": (CRUZADO, """for _, it in each('buoy') do state.tally = math.max(state.tally, math.abs(it.at.y))
if f > 200 then near(waves.depth(it.at), 0, 0.15) end end if f == 400 then assert(state.tally > 0.4, state.tally) end""", 401),
    "a quebra não anda por igual": (CRUZADO, """local last, high, low = nil, -9, 9
for x = -40, 40, 2 do local at = waves.at(me, 20, x) if last then local d = at.y - last high, low = math.max(high, d), math.min(low, d) end last = at.y end
assert(high > 0.05 and low < -0.05, `{high} {low}`)""", 2),
}


class Boiar(ComCenas):
    def test_mar_cruzado(self):
        self.provas(MAR_CRUZADO, {"wave.luau": (JOGOS / "mar" / "wave.luau").read_bytes()}, ("false",))

    def test_ondulacao_impossivel(self):
        jogo = self.pasta / "alta"
        jogo.mkdir()
        (jogo / "components.luau").write_text(COMPONENTES, encoding="utf8")
        (jogo / "wave.luau").write_bytes((JOGOS / "mar" / "wave.luau").read_bytes())
        (jogo / "game.luau").write_text(REGRAS % ("false", "spawn('swell', { swellHigh = 3, swellLong = 5 }) "
                                                  "spawn('wave') spawn('buoy')", ""), encoding="utf8")
        r = roda(jogo, "--steps", 2)
        self.assertEqual(r.returncode, 1)
        self.assertIn("swellHigh", r.stderr)

    def test_cascos(self):
        self.provas(CASCOS, CASCO)

    def test_boiar(self):
        self.provas(BOIAR)

    def test_valores_impossiveis(self):
        for campo, valor in (("buoyRest", 0), ("buoyDrag", -1), ("buoyLeak", -1), ("buoyFull", 2)):
            with self.subTest(campo):
                jogo = self.pasta / campo
                jogo.mkdir()
                (jogo / "components.luau").write_text(COMPONENTES, encoding="utf8")
                inicio = f"spawn('buoy', {{ {campo} = {valor} }})"
                (jogo / "game.luau").write_text(REGRAS % ("false", inicio, ""), encoding="utf8")
                r = roda(jogo, "--steps", 2)
                self.assertEqual(r.returncode, 1)
                self.assertIn(campo, r.stderr)


if __name__ == "__main__":
    unittest.main()
