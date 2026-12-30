"""Cenas em arquivo: peças, objetos prontos, filhos presos ao pai, abrir e fechar pela distância."""
import unittest

from partida import ComPasta, diferenca, diferencas, resumos, roda

COMPONENTES = "return { state = { count = 0, box = entity }, foe = { hp = 3 }, wheel = { size2 = 1.0 } }"

CARRO = """return { objects = {
    { "look", "body", called = "hull", model = "box", kind = "moved", at = vector.create(0, 1, 0) },
    { "look", "wheel", "child", called = "front", parent = "hull", localAt = vector.create(1, -0.5, 0) },
    { "look", "wheel", "child", parent = "hull", localAt = vector.create(-1, -0.5, 0) },
    { "lamp", "child", called = "light", parent = "front", localAt = vector.create(1, 0, 0), power = 2 },
} }"""


class Cenas(ComPasta):
    def jogo(self, regras, **cenas):
        pasta = self.pasta / "jogo"
        pasta.mkdir(exist_ok=True)
        (pasta / "components.luau").write_text(COMPONENTES, encoding="utf8")
        (pasta / "game.luau").write_text("local v = vector.create\nlocal function near(a, b) "
                                         "assert(vector.magnitude(a - b) < 1e-3, `{a} em vez de {b}`) end\n" +
                                         regras, encoding="utf8")
        for nome, texto in cenas.items():
            (pasta / f"{nome}.scene.luau").write_text(texto, encoding="utf8")
        return pasta

    def passa(self, regras, passos=3, **cenas):
        r = roda(self.jogo(regras, **cenas), "--steps", passos)
        self.assertEqual(r.returncode, 0, r.stderr)

    def falha(self, trecho, cena, **outras):
        r = roda(self.jogo('return { start = function() scenes.open("a.scene.luau") end, step = function() end }',
                           a=cena, **outras), "--steps", 1)
        self.assertEqual(r.returncode, 1)
        self.assertIn(trecho, r.stderr)

    def test_pecas_e_filhos(self):
        self.passa("""return { start = function()
            local car = scenes.open("car.scene.luau", { at = v(10, 0, 0), turn = v(0, math.pi / 2, 0) })
            local hull = scenes.find("hull")
            near(hull.at, v(10, 1, 0))
            near(scenes.find("front").at, v(10, 0.5, -1))
            near(scenes.find("light", car).at, v(10, 0.5, -2))
            assert(scenes.find("light").power == 2 and scenes.find("nobody") == nil)
            state.box = car
            hull.speed = v(60, 0, 0)
        end, step = function()
            if frame() == 1 then
                near(scenes.find("hull").at, v(11, 1, 0)) near(scenes.find("light").at, v(11, 0.5, -2))
                scenes.find("front"):destroy()
            elseif frame() == 2 then
                assert(scenes.find("light") == nil and #each("wheel") == 1)
                state.box:destroy()
            elseif frame() == 3 then
                assert(#each("piece") == 0 and #each("wheel") == 0)
            end
        end }""", 4, car=CARRO)

    def test_corpo_preso_leva_gente_e_empurra(self):
        # O navio anda, sobe e vira; o convés é filho dele, e a tábua, filha do convés.
        regras = """return { start = function()
            state.box = scenes.open("ship.scene.luau")
        end, step = function()
            local hull, deck, man = scenes.find("hull"), scenes.find("deck"), scenes.find("man")
            hull.speed, hull.spin = v(2, 0.5, 0), v(0, 0.3, 0)
            local side = scenes.find("plank").at - man.at
            if frame() == 20 then state.count = vector.magnitude(side) end
            if frame() > 20 then
                assert(man.grounded and man.ground == deck, `sem chão no quadro {frame()}`)
                assert(math.abs(vector.magnitude(side) - state.count) < 0.06, `escorregou no quadro {frame()}`)
                assert(math.abs(vector.magnitude(man.speed)) < 1e-3, `{man.speed}`)
            end
            if frame() == 150 then
                assert(hull.at.x > 4.5 and man.at.x > 3, `{hull.at} {man.at}`)
                assert(scenes.find("crate").at.x > 8.5, `{scenes.find("crate").at}`)
                near(deck.at, hull.at + v(0, 1, 0))
                deck.parent = entity
            elseif frame() == 152 then
                near(deck.speed, v(0, 0, 0))
            end
        end }"""
        navio = """return { state = { gravity = vector.create(0, -10, 0) }, objects = {
            { "body", called = "hull", kind = "moved", ghost = true, size = vector.create(1, 1, 1) },
            { "body", "child", called = "deck", parent = "hull", kind = "moved",
              localAt = vector.create(0, 1, 0), size = vector.create(6, 0.2, 6) },
            { "body", "child", called = "plank", parent = "deck", kind = "moved",
              localAt = vector.create(1.5, 0.5, 0), size = vector.create(0.2, 0.8, 3) },
            { "walker", called = "man", shape = "capsule", size = vector.create(0.6, 1.8, 0),
              at = vector.create(-1, 2.1, 0) },
            { "body", kind = "fixed", at = vector.create(9, 0.5, 0), size = vector.create(4, 1, 20) },
            { "body", called = "crate", at = vector.create(7.8, 1.5, 0), size = vector.create(1, 1, 1) },
        } }"""
        self.passa(regras, 153, ship=navio)
        jogo = self.jogo(regras, ship=navio)
        inteira = resumos(jogo, "--steps", 150, "--photos", self.pasta)
        self.assertEqual(diferencas(range(0, 150, 17), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", 150)), [])

    def test_cena_dentro_de_cena(self):
        self.passa("""return { start = function()
            scenes.open("fleet.scene.luau", { at = v(0, 0, 5) })
            local cars = each("scene")
            assert(#cars == 3 and #each("wheel") == 4)
            local second = scenes.find("second")
            near(scenes.find("hull", second).at, v(8, 1, 5))
            assert(scenes.find("light", second).power == 9 and scenes.find("light", scenes.find("first")).power == 2)
            assert(state.exposure == 0.5)
        end, step = function() end }""", car=CARRO, fleet="""return { state = { exposure = 0.5 }, objects = {
            { "scene", called = "first", sceneFile = "car.scene.luau" },
            { "scene", called = "second", sceneFile = "car.scene.luau", at = vector.create(8, 0, 0),
              with = { light = { power = 9 } } },
        } }""")

    def test_abre_e_fecha_pela_distancia(self):
        regras = """return { start = function()
            state.eye, state.toward = v(100, 0, 0), v(0, 0, -100)
            scenes.open("road.scene.luau")
        end, step = function()
            state.eye = v(math.abs(frame() - 100), 0, 0)
            local open = 0
            for _, one in each("scene") do if one.opened and one.openWithin > 0 then open += 1 end end
            local x = math.abs(frame() - 1 - 100)
            if frame() > 1 and x < 40 then assert(open == 1, `aberta a {x}`) end
            if x > 45 then assert(open == 0 and #each("wheel") == 0, `fechada a {x}`) end
            state.count += #each("wheel")
        end }"""
        estrada = """return { objects = {
            { "scene", sceneFile = "car.scene.luau", openWithin = 40 },
        } }"""
        self.passa(regras, 200, car=CARRO, road=estrada)
        # Abrir e fechar faz parte da partida: continua igual de qualquer quadro.
        jogo = self.jogo(regras, car=CARRO, road=estrada)
        inteira = resumos(jogo, "--steps", 200, "--photos", self.pasta)
        self.assertEqual(diferencas(range(0, 200, 13), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", 200)), [])

    def test_foto_do_comeco_sem_quem_ja_saiu(self):
        # A cena abre perto do olho e fecha antes do primeiro passo: a foto do quadro 0 não a guarda.
        jogo = self.jogo("""return { start = function()
            scenes.open("road.scene.luau")
            state.eye, state.toward = v(100, 0, 0), v(0, 0, -100)
        end, step = function() assert(#each("wheel") == 0) end }""", car=CARRO, road="""return { objects = {
            { "scene", sceneFile = "car.scene.luau", openWithin = 40 },
        } }""")
        inteira = resumos(jogo, "--steps", 3, "--photos", self.pasta)
        self.assertIsNone(diferenca(jogo, self.pasta, inteira, 0, "--steps", 3))

    def test_erro_diz_onde_esta(self):
        casos = {
            'return { objects = { { "look", glow = true } } }': "a.scene.luau: objeto 1: glow é",
            'return { objects = { { "loko" } } }': "não há um componente chamado loko",
            'return { objects = { { "look", called = "x", hpp = 1 } } }': "objeto 1 (x): não há um campo chamado hpp",
            'return { objects = { { "look", hp = 1 } } }': "hp é de foe, que falta nele",
            'return { objects = { { "child", parent = "dad" } } }': "não há dad",
            'return { objects = { { "look", called = "x" }, { "look", called = "x" } } }': "o nome se repete",
            'return { objects = { { "scene", sceneFile = "a.scene.luau" } } }': "a cena está dentro dela mesma",
            'return { objects = { { "scene", sceneFile = "b.scene.luau" } } }': "b.scene.luau",
            'return { objects = { { "scene", sceneFile = "b.png" } } }': "termina com .scene.luau",
            "return { }": "falta objects",
            "return {\n objects = {": "a.scene.luau:2",
            'return { objects = { { "child", called = "a", parent = "b" }, { "child", called = "b", '
            'parent = "a" } } }': "presos um ao outro",
        }
        for cena, trecho in casos.items():
            with self.subTest(cena):
                self.falha(trecho, cena)


if __name__ == "__main__":
    unittest.main()
