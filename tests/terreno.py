"""O terreno: a física passa onde o desenho passa, os cortes emendam e os erros dizem o lugar."""
import math
import struct
import unittest
import zlib

from cenas import ComCenas
from malhas import figura
from partida import roda

LADO = 33


def alturas(largura, fundo, altura):
    """Um .png cinza de 16 bits. altura(x, z) vai de 0 a 1."""
    def bloco(nome, dados):
        return struct.pack(">I", len(dados)) + nome + dados + struct.pack(">I", zlib.crc32(nome + dados))
    cru = b"".join(b"\0" + struct.pack(f">{largura}H", *(round(65535 * altura(x, z)) for x in range(largura)))
                   for z in range(fundo))
    return (b"\x89PNG\r\n\x1a\n" + bloco(b"IHDR", struct.pack(">IIBBBBB", largura, fundo, 16, 0, 0, 0, 0)) +
            bloco(b"IDAT", zlib.compress(cru)) + bloco(b"IEND", b""))


def terreno(imagem, extra=""):
    return f"""return {{ heights = "{imagem}.png", size = vector.create(64, 8, 32), {extra}
        layers = {{ {{ image = "cor.png" }}, {{ image = "cor.png", slope = {{ 30, 45 }} }} }} }}""".encode()


ARQUIVOS = {
    "cor.png": figura(4, 4, lambda x, y: (120, 120, 120, 255)),
    "rampa.png": alturas(LADO, LADO, lambda x, z: x / (LADO - 1)),
    "ondas.png": alturas(65, LADO, lambda x, z: 0.5 + 0.2 * math.sin(x / 5) * math.cos(z / 7)),
    "largo.png": alturas(65, 17, lambda x, z: 0.25),
    "rampa.terrain.luau": terreno("rampa"),
    "ondas.terrain.luau": terreno("ondas"),
    "esquerda.terrain.luau": terreno("ondas", "cut = { 0, 0, 32, 32 },"),
    "direita.terrain.luau": terreno("ondas", "cut = { 32, 0, 32, 32 },"),
    "largo.terrain.luau": terreno("largo"),
}
CHAO = "solid(v(%s, 10, 0), v(1, 1, 1), { shape = 'mesh', solid = '%s.terrain.luau' }) "
CASOS = {
    "sobe a rampa na altura dela": (
        CHAO % (0, "rampa") + "state.me = hero(v(4, 12, 16))",
        "if f > 60 then near(me.at.y, 10 + me.at.x / 8 + 0.9, 0.04) near(me.speed.x, 5, 0.05) assert(me.grounded) "
        "end go(5)", 200),
    "a busca acha a altura da imagem": (
        CHAO % (0, "ondas") + "state.me = thing(v(0, 30, 40), { kind = 'fixed' })",
        "if f == 1 then for x = 0, 60, 4 do for z = 1, 31, 5 do local hit = physics.cast(v(x + 0.001, 30, z), "
        "v(x + 0.001, 5, z)) near(hit.at.y, 14 + 1.6 * math.sin(x / 5) * math.cos(z / 7), 0.03) end end end", 3),
    "passa de um corte ao outro": (
        CHAO % (0, "esquerda") + CHAO % (32, "direita") + "state.me = hero(v(20, 17, 14))",
        "if f > 60 then assert(me.grounded, `voou em {me.at}`) near(me.speed.x, 4, 0.1) end go(4)", 340),
    "imagem que não é quadrada": (
        CHAO % (0, "largo") + "state.me = hero(v(60, 14, 30)) state.other = hero(v(2, 14, 2)) "
        "state.third = thing(v(30, 14, 33), { flat = false })",
        "if f == 60 then near(me.at.y, 12.9) near(state.other.at.y, 12.9) assert(state.third.at.y < 12) end", 61),
}


class Terreno(ComCenas):
    def test_corpos(self):
        self.provas(CASOS, ARQUIVOS)

    def test_erro_diz_onde_esta(self):
        pasta = self.pasta / "jogo"
        pasta.mkdir()
        for nome, dados in ARQUIVOS.items():
            (pasta / nome).write_bytes(dados)
        (pasta / "components.luau").write_text("return { state = { count = 0 } }", encoding="utf8")
        casos = {
            (b"return { }", "mesh"): "heights é a imagem",
            (terreno("rampa", "cut = { 1, 2 },"), "mesh"): "cut são quatro inteiros",
            (terreno("rampa", "cut = { 30, 0, 8, 8 },"), "mesh"): "ela tem 32 por 32 quadrados",
            (terreno("nada"), "mesh"): "nada.png",
            (terreno("rampa"), "hull"): "e não hull",
            (terreno("rampa").replace(b"30, 45", b"45, 30"), "mesh"): "layers[2]",
            (terreno("rampa").replace(b"slope = { 30, 45 }", b"paint = 1"), "mesh"): "usa paint, mas falta a imagem",
            (terreno("rampa").replace(b"layers", b"camadas"), "mesh"): "layers é uma lista",
        }
        for (dados, forma), trecho in casos.items():
            with self.subTest(trecho):
                (pasta / "ruim.terrain.luau").write_bytes(dados)
                (pasta / "game.luau").write_text(
                    f'return {{ start = function() spawn("body", {{ kind = "fixed", shape = "{forma}", '
                    'solid = "ruim.terrain.luau" }) end, step = function() end }', encoding="utf8")
                r = roda(pasta, "--steps", 1)
                self.assertEqual(r.returncode, 1)
                self.assertIn(trecho, r.stderr)


if __name__ == "__main__":
    unittest.main()
