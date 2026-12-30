"""Mapas de blocos: o que segura, o que se atravessa, as rampas, os lugares marcados e os erros."""
import unittest

from cenas import ComCenas
from malhas import figura
from partida import roda

LETRAS = """image = "cores.png", cell = 4, marks = "o", key = {
    ["#"] = { 0, 0 }, ["="] = { 1, 0, shape = "ledge" }, ["f"] = { 2, 0, shape = "none" },
    ["/"] = { 3, 0, ramp = "right" }, ["\\\\"] = { 3, 0, ramp = "left" },
    ["^"] = { 3, 0, ramp = "far" }, ["v"] = { 3, 0, ramp = "near" } }"""


def mapa(*linhas, extra=""):
    linhas = ", ".join('"' + linha.replace("\\", "\\\\") + '"' for linha in linhas)
    return f"return {{ {LETRAS}, {extra} rows = {{ {linhas} }} }}".encode()


ARQUIVOS = {
    "cores.png": figura(16, 4, lambda x, y: (60 * (x // 4), 100, 200, 255)),
    "reto.map.luau": mapa("." * 40, "#" * 40, "#" * 40),
    "morro.map.luau": mapa("....../######\\......", "...../########\\.....", "####################"),
    "lajes.map.luau": mapa("...", "===", "...", "...", "...", "===", "...", "...", "...", "...", "###"),
    "poço.map.luau": mapa("#..o..#", "#.fff.#", "#######"),
    "piso.map.luau": f"""return {{ {LETRAS}, floor = true, layers = {{
        {{ "########", "########", "########", "########" }},
        {{ "..../###", "..../###", "..o./###", "..../###" }} }} }}""".encode(),
    "morro3d.map.luau": f"""return {{ {LETRAS}, floor = true, size = 2, depth = 1, layers = {{
        {{ "##", "##", "##", "##", "##", "##" }}, {{ "##", "##", "^^", "..", "..", ".." }} }} }}""".encode(),
    "raso.map.luau": mapa("." * 20, "#" * 20, extra="depth = 0,"),
}
MAPA = "solid(v(0, 10, 0), v(1, 1, 1), { shape = 'mesh', solid = '%s.map.luau%s' }) "

CASOS = {
    "anda nas emendas sem tropeçar": (
        MAPA % ("reto", "") + "state.me = hero(v(2, 13, 0))",
        "if f > 40 then near(me.at.y, 12.9) near(me.speed.x, 8) assert(me.grounded) end go(8)", 200),
    "anda em mapa de figuras planas": (
        MAPA % ("raso", "") + "state.me = hero(v(2, 12, 0))",
        "if f > 40 then near(me.at.y, 11.9) near(me.speed.x, 5) assert(me.grounded) end go(5)", 150),
    "caixa desliza sem parar na emenda": (
        MAPA % ("reto", "") + "state.me = thing(v(2, 12.5, 0), { size = v(1, 1, 1), friction = 0 })",
        "if f == 30 then me.speed = v(6, 0, 0) end if f > 32 then near(me.at.y, 12.5, 0.04) "
        "near(me.speed.x, 6, 0.1) end", 220),
    "sobe e desce as rampas": (
        MAPA % ("morro", "") + "state.me = hero(v(1, 12, 0))",
        "if f == 120 then near(me.at.y, 13.9) end if f > 30 then near(me.speed.x, 5, 0.05) "
        "assert(me.grounded, `voou em {me.at}`) end if f == 212 then near(me.at.y, 11.9) end go(5)", 213),
    "pula pelas lajes de baixo para cima": (
        MAPA % ("lajes", "") + MAPA % ("lajes", "#ledges") + "state.me = hero(v(1.5, 12, 0))",
        "if f == 60 then near(me.at.y, 11.9) me.speed = v(0, 11, 0) end "
        "if f == 180 then near(me.at.y, 16.9) assert(me.grounded) me.speed = v(0, 10.5, 0) end "
        "if f == 330 then near(me.at.y, 20.9) assert(me.grounded) end", 331),
    "bola descansa na laje": (
        MAPA % ("lajes", "") + MAPA % ("lajes", "#ledges") +
        "state.me = thing(v(1.5, 23, 0), { shape = 'sphere' }) "
        "state.other = thing(v(0.6, 11.6, 0), { shape = 'sphere', speed = v(0, 11.5, 0) })",
        "if f > 120 then near(me.at.y, 20.5) end if f > 200 then near(state.other.at.y, 16.5) end", 260),
    "atravessa o enfeite e para na parede": (
        MAPA % ("poço", "") + "state.me = hero(v(2, 12, 0))",
        "if f > 100 then near(me.at.x, 5.7, 0.04) near(me.at.y, 11.9) end go(5)", 140),
    "mapa visto de cima": (
        MAPA % ("piso", "") + "state.me = hero(v(1, 12, 2))",
        "if f == 100 then near(me.at.y, 12.9) assert(me.grounded) near(me.at.x, 1 + 98 / 60 * 3, 0.2) end go(3)", 101),
    "rampa para longe": (
        MAPA % ("morro3d", "") + "state.me = hero(v(2, 12, 11))",
        "me.speed = v(0, me.speed.y, -4) if f == 150 and me.at.z < 10 then near(me.at.y, 12.9) "
        "near(me.at.z, 1, 0.3) end", 151),
}


class Blocos(ComCenas):
    def jogo(self, regras, **mapas):
        pasta = self.pasta / "jogo"
        pasta.mkdir(exist_ok=True)
        (pasta / "components.luau").write_text("return { state = { count = 0 } }", encoding="utf8")
        (pasta / "game.luau").write_text(regras, encoding="utf8")
        for nome, dados in {**ARQUIVOS, **{f"{n}.map.luau": d for n, d in mapas.items()}}.items():
            (pasta / nome).write_bytes(dados)
        return pasta

    def test_corpos(self):
        self.provas(CASOS, ARQUIVOS)

    def test_lugares_marcados(self):
        r = roda(self.jogo("""return { start = function()
            local one = scenes.marks("poço.map.luau", "o")
            assert(#one == 1 and one[1] == vector.create(3.5, 2.5, 0))
            assert(#scenes.marks("poço.map.luau", "f") == 3)
            assert(scenes.marks("piso.map.luau", "o")[1] == vector.create(2.5, 1.5, 2.5))
            local good, why = pcall(scenes.marks, "poço.map.luau", "z")
            assert(not good and string.find(why, "não tem a letra"))
        end, step = function() end }"""), "--steps", 1)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_erro_diz_onde_esta(self):
        inicio = """return { start = function() spawn("body", { kind = "fixed", shape = "mesh",
            solid = "ruim.map.luau%s" }) end, step = function() end }"""
        casos = {
            mapa("#z"): "camada 1, linha 1, coluna 2: “z” não está em key",
            mapa("..."): "não tem blocos que segurem",
            b"return { rows = { '#' } }": "Só image é obrigatório",
            b"return { image = 'a.png' }": "falta key",
            b"return { image = 'a.png', key = { ['##'] = { 0, 0 } }, rows = { '#' } }": 'key["##"]',
            b"return { image = 'a.png', key = { ['#'] = { 0, 0, ramp = 'up' } }, rows = { '#' } }": 'key["#"]',
            b"return { image = 'a.png', key = { ['#'] = { 0, 0 } } }": "falta rows",
            b"return { image = 'a.png', depth = 0, floor = true, key = {}, rows = { '.' } }": "depth = 0",
        }
        for dados, trecho in casos.items():
            with self.subTest(trecho):
                r = roda(self.jogo(inicio % "", ruim=dados), "--steps", 1)
                self.assertEqual(r.returncode, 1)
                self.assertIn(trecho, r.stderr)
                self.assertIn("ruim.map.luau", r.stderr)
        r = roda(self.jogo(inicio % "#ledges", ruim=mapa("#")), "--steps", 1)
        self.assertIn("o mapa não tem lajes", r.stderr)


if __name__ == "__main__":
    unittest.main()
