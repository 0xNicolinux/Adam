"""Quem anda, corre, salta e golpeia: o movimento sai da velocidade, em sprite e em .glb."""
import unittest
from concurrent.futures import ThreadPoolExecutor

from cenas import COMPONENTES, REGRAS, ComCenas
from malhas import figura
from partida import JOGOS, diferenca, diferencas, resumos, roda

SPRITE = b"""return { image = "fila.png", cell = 4, tall = 2, clips = { idle = { 0, 0 }, walk = { 1, 0, count = 2, rate = 4 },
run = { frames = { { 3, 0 }, { 1, 0 } }, rate = 8 }, up = { 0, 1 }, down = { 1, 1 }, land = { 2, 1, count = 2, rate = 10 },
hit = { 0, 1, count = 4, rate = 20 } } }"""
MOVES = b"""return { ground = { { clip = "idle" }, { clip = "walk", speed = 2 }, { clip = "run", speed = 6 } },
rise = "up", fall = "down", land = "land", blend = 0.2, plays = { hit = "hit", spin = { clip = "run", loops = true } } }"""
ARQUIVOS = {"fila.png": figura(16, 8, lambda x, y: (x * 15, y * 30, 90, 255)), "a.sprite.luau": SPRITE, "a.moves.luau": MOVES}

# Exigido em todo sistema: o corpo cai da pose, e as contas dela também precisam ser as mesmas.
RESUMO_PATIO = "5eb1fd74a2ede218"

ATOR = """state.me = hero(v(0, 0.95, 0)) state.me:add("look") state.me:add("actor")
state.me.model, state.me.actorMoves = "%s", "%s" """
DESENHO = ATOR % ("a.sprite.luau", "a.moves.luau")

CASOS = {
    "a passada acompanha a velocidade": (DESENHO, """go(2) -- uma volta de meio segundo a 2 m/s cobre 1 m
if f == 60 then state.far = v(me.at.x, me.actorStride, 0) end
if f == 75 then local walked = me.at.x - state.far.x near((state.far.y + walked) % 1, me.actorStride, 0.05) near(me.actorPace, 2) end""", 76),
    "vira-se para onde anda e continua assim": (DESENHO, """go(if f < 30 then 3 elseif f < 60 then -3 else 0)
if f == 25 then near(me.actorYaw, 0) end if f == 50 or f == 90 then near(me.actorYaw, math.pi) end""", 91),
    "olha para onde as regras mandam": (DESENHO, """go(3) me.actorFacing = v(-1, 0, 0)
if f == 30 then near(me.actorYaw, math.pi) end""", 31),
    "sobe, cai e pousa": (DESENHO, """if f == 10 then go(0, 5) end
if f == 20 then near(me.actorAir, 1) near(me.actorFall, 0) end
if f == 60 then near(me.actorAir, 1) near(me.actorFall, 1) end
if me.actorLand >= 0 then state.tally += 1 assert(me.grounded and me.actorAir == 0) end
if f == 120 then near(state.tally, 12, 1.1) near(me.actorLand, -1) end""", 121),
    "um degrau não é uma queda": (DESENHO + "solid(v(-6, 0.1, 0), v(10, 0.2, 10)) state.me.at = v(-3, 1.15, 0)",
        "go(3) assert(me.actorAir == 0, me.offGround)", 90),
    "faz uma vez e avisa que acabou": (DESENHO, """if f == 5 then me.plays = "hit" end
if f == 10 then assert(me.plays == "hit" and me.actorPlay == 1) near(me.playTime, 5 / 60, 0.02) end
if f == 25 then assert(me.plays == "" and me.actorDoing == "", me.playTime) end""", 26),
    "repete até as regras pararem": (DESENHO, """if f == 5 then me.plays = "spin" end
if f == 100 then assert(me.plays == "spin") me.plays = "" end if f == 103 then assert(me.actorDoing == "") end""", 104),
}
# O mesmo ator em um .glb com ossos: agora os movimentos se misturam aos poucos.
BONECO = ATOR % ("boneco.glb", "boneco.moves.luau")
COM_OSSOS = {
    "mistura aos poucos e volta": (BONECO, """if f == 5 then me.plays = "slash" end
if f == 9 then assert(me.actorPlay > 0.2 and me.actorPlay < 0.8, me.actorPlay) end
if f == 60 then assert(me.plays == "" and me.actorWas == "" ) end""", 61),
    "de um golpe a outro sem salto": (BONECO, """if f == 5 then me.plays = "slash" end
if f == 20 then me.plays = "" end if f == 21 then assert(me.actorWas == "slash" and me.actorWasPlay > 0.8) end
if f == 40 then assert(me.actorWas == "") end""", 41),
    "caído na água, o corpo boia": (BONECO + "spawn('pool', { at = v(0, 3, 0), poolSize = v(40, 3, 8), poolWaves = 0 }) "
        "state.me.at = v(0, 3.5, 0)", """if f == 1 then me.limp = true end
if f == 600 then local wet = 0 for _, it in each("limb", "buoy") do wet += it.buoyWet assert(it.at.y > 1.8, it.at.y) end
assert(wet > 9 and me.at.y > 2.2, wet) end""", 601),
    "o corpo cai com os pedaços presos": (BONECO, """if f < 30 then go(3) end
if f == 30 then me.limp = true me.limpPush = v(1, 0, 0) end
if f == 31 then assert(#each("limb") == 13, #each("limb")) end
if f == 200 then assert(me.at.y < 0.4, me.at.y)
for _, it in each("limb", "joint") do
local function pin(body, at) local a = vector.magnitude(body.turn) if a < 1e-6 then return body.at + at end
local k = body.turn / a return body.at + at * math.cos(a) + vector.cross(k, at) * math.sin(a) + k * vector.dot(k, at) * (1 - math.cos(a)) end
assert(vector.magnitude(pin(it.from, it.fromPin) - pin(it.to, it.toPin)) < 0.03, it.limbIndex) end end""", 201),
    "levanta-se aos poucos e os pedaços somem": (BONECO, """if f == 10 then me.limp = true end if f == 120 then me.limp = false end
if f == 125 then assert(me.actorRise > 0.9 and not me.actorLimp and not me.ghost and #each("limb", "body") == 0) end
if f == 185 then assert(me.actorRise == 0 and #each("limb") == 0, me.actorRise) end
if f == 200 then assert(me.grounded) near(me.at.y, 0.9, 0.05) end""", 201),
    "derrubado de novo enquanto se levanta": (BONECO, """if f == 10 or f == 150 then me.limp = true end if f == 120 or f == 220 then me.limp = false end
if f == 152 then assert(#each("limb") == 13 and #each("limb", "body") == 13 and me.actorRise == 0, #each("limb")) end
if f == 290 then assert(me.grounded and #each("limb") == 0) end""", 291),
    "o dono some e os pedaços também": (BONECO, """if f == 10 then me.limp = true end if f == 60 then me:destroy() end
if f == 62 then assert(#each("limb") == 0, #each("limb")) end""", 64),
}
NO_ESPACO = {
    "vira-se pelo lado mais curto": (BONECO, """me.speed = if f < 60 then v(0.5, 0, -3) else v(-0.5, 0, -3)
if f == 55 then near(math.abs(me.actorYaw), math.pi - math.atan(1 / 6), 0.05) end
if f > 60 then assert(math.abs(me.actorYaw) > 2.8, me.actorYaw) end""", 90),
    "olha para um lado e anda para outro": (BONECO, """me.actorFacing = v(0, 0, 1)
me.speed = if f < 60 then v(2, 0, 0) elseif f < 120 then v(0, 0, -2) else v(0, 0, 2)
if f == 55 then near(me.actorSlant, math.pi / 2, 0.05) assert(not me.actorBack) end
if f == 110 then near(me.actorSlant, 0, 0.05) assert(me.actorBack) state.far = v(me.actorStride, 0, 0) end
if f == 112 then assert((state.far.x - me.actorStride) % 1 < 0.2, "a passada não voltou") end
if f == 175 then near(me.actorSlant, 0, 0.05) assert(not me.actorBack) near(me.actorYaw, 0, 0.05) end""", 176),
    "embaixo da mesa, arrasta-se para fora": (BONECO, """if f == 1 then me.limp = true end
if f == 90 then solid(v(0, 0.95, 0), v(3, 0.1, 2.4)) end if f == 100 then me.limp = false end
if f == 112 then assert(me.actorLimp and me.actorCrawls, `{me.at}`) end
if f > 102 and not me.actorLimp and state.tally == 0 then state.tally = f
assert(math.abs(me.at.x) > 1.7 or math.abs(me.at.z) > 1.4, `{me.at}`) end
if f == 420 then assert(state.tally > 0 and me.actorRise == 0 and me.grounded, state.tally) near(me.at.y, 0.9, 0.05) end""", 421),
    "sem lugar nenhum, espera caído": (BONECO, """if f == 1 then me.limp = true end
if f == 90 then state.other = solid(v(0, 0.95, 0), v(14, 0.1, 14)) end if f == 100 then me.limp = false end
if f == 200 then assert(me.actorLimp and not me.actorCrawls) state.other:destroy() end
if f == 205 then assert(not me.actorLimp and me.actorRise > 0) end""", 206),
    "um corpo caído para no outro": (BONECO + """state.other = spawn("look", "actor", { at = v(0, 1.4, 0), model = "boneco.glb", actorMoves = "boneco.moves.luau" })""", """
if f == 5 then me.limp = true end if f == 120 then state.other.limp = true end
if f == 400 then local top = 0 for _, it in each("limb", "body") do if it.limbOf == state.other then top = math.max(top, it.at.y) end end
assert(top > 0.2, top) end""", 401),
    "em cima de quem anda, fica parado": (BONECO + """state.other = spawn("body", { kind = "moved", at = v(0, 0.1, 0), size = v(6, 0.2, 6) })
state.me.at = v(0, 1.15, 0)""", """state.other.speed = v(2, 0, 0) me.speed = v(0, me.speed.y, 0)
if f == 90 then assert(me.at.x > 1.5, me.at) near(me.actorPace, 0, 0.1) end""", 91),
}


class Atores(ComCenas):
    def test_o_corpo_escolhe_o_movimento(self):
        self.provas(CASOS, ARQUIVOS)
        self.assertEqual(self.fotos(self.pasta / "false3", 121), [])

    def test_com_ossos(self):
        arquivos = {nome: (JOGOS / "patio" / nome).read_bytes() for nome in ("boneco.glb", "boneco.moves.luau")}
        self.provas(COM_OSSOS, arquivos)
        subida = self.pasta / f"false{list(COM_OSSOS).index('levanta-se aos poucos e os pedaços somem')}"
        self.assertEqual(self.fotos(subida, 201, range(118, 190, 9)), [])
        # Os de 3D usam pastas próprias, para não apagar as de cima.
        self.pasta = self.pasta / "espaco"
        self.pasta.mkdir()
        self.provas(NO_ESPACO, arquivos, planos=("false",))

    def test_corpo_caido_continua_igual_de_qualquer_foto(self):
        self.assertEqual(self.fotos(JOGOS / "patio", 1001, range(780, 1000, 23)), [])
        self.assertEqual(resumos(JOGOS / "patio", "--steps", 1001)[-1], f"1001 {RESUMO_PATIO}")

    def test_o_telhado_chega_ao_fim(self):
        # O próprio jogo confere quem sobrou e onde.
        r = roda(JOGOS / "telhado", "--steps", 1201)
        self.assertEqual(r.returncode, 0, r.stderr)

    def fotos(self, jogo, passos, quais=None):
        """A partida continua igual de qualquer foto."""
        inteira = resumos(jogo, "--steps", passos, "--photos", self.pasta)
        return diferencas(quais or range(0, passos, 17), lambda q: diferenca(jogo, self.pasta, inteira, q, "--steps", passos))

    def test_erros_dizem_o_que_corrigir(self):
        arquivos = [
            ({"a.moves.luau": MOVES.replace(b'"walk"', b'"stroll"')}, "não há um movimento chamado “stroll”"),
            ({"a.moves.luau": MOVES.replace(b"speed = 6", b"speed = 1")}, "ground[3]"),
            ({"a.moves.luau": b"return {}"}, "falta ground"),
            ({"a.moves.luau": MOVES.replace(b"loops = true", b"loops = 3")}, "plays.spin"),
            ({"a.sprite.luau": SPRITE.replace(b"count = 2", b"count = 0")}, "clips."),
            ({"a.sprite.luau": SPRITE.replace(b"{ 3, 0 }", b"{ 9, 0 }")}, "não há um quadrado na coluna 9, linha 0"),
            ({"a.sprite.luau": SPRITE.replace(b"cell = 4", b"cell = 0")}, "cell, a altura de cada quadro"),
            ({"a.sprite.luau": SPRITE.replace(b"fila.png", b"some.png")}, "some.png"),
        ]
        linhas = [("state.me.limp = true", "limp só vale em um .glb com ossos"), ("state.me.plays = 'jump'", "plays não tem “jump”"),
                  ("state.me.model = 'box'", "actor pede um look com um .glb ou .sprite.luau")]

        def erro(caso):
            numero, (troca, passo, trecho) = caso
            jogo = self.pasta / f"erro{numero}"
            jogo.mkdir()
            (jogo / "components.luau").write_text(COMPONENTES, encoding="utf8")
            (jogo / "game.luau").write_text(REGRAS % ("true", DESENHO, passo), encoding="utf8")
            for nome, dados in {**ARQUIVOS, **troca}.items():
                (jogo / nome).write_bytes(dados)
            return trecho, roda(jogo, "--steps", 3)

        todos = [(troca, "", trecho) for troca, trecho in arquivos] + [({}, passo, trecho) for passo, trecho in linhas]
        with ThreadPoolExecutor(4) as grupo:
            for trecho, r in grupo.map(erro, enumerate(todos)):
                with self.subTest(trecho):
                    self.assertEqual(r.returncode, 1)
                    self.assertIn(trecho, r.stderr)


if __name__ == "__main__":
    unittest.main()
