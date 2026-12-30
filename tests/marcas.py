"""As marcas pegam nas superfícies dentro da caixa delas, na ordem pedida, e só no que as aceita.

Roda sem abrir janela, com a validação do Vulkan ligada.
"""
import unittest

from malhas import figura
from quadro import Quadro

# Uma parede branca de frente para a câmera, com 67 pontos por metro.
PAREDE = 'local wall = spawn("look", { model = "box", at = vector.create(0, 0, -0.5), scale = vector.create(9, 9, 1) }) '
MEIO = (240, 135)


def marca(**campos):
    padrao = {"decalSize": "vector.create(1, 1, 0.5)", "decalTint": "vector.create(1, 0, 0)"}
    return 'spawn("decal", { ' + ", ".join(f"{k} = {v}" for k, v in {**padrao, **campos}.items()) + " }) "


class Marcas(Quadro):
    def cor(self, objeto, x=MEIO[0], y=MEIO[1]):
        return self.palco(PAREDE + objeto)[y][x][:3]

    def vermelho(self, cor):
        return cor[0] > cor[1] + 50

    def test_pinta_so_dentro_da_caixa(self):
        self.assertTrue(self.vermelho(self.cor(marca())))
        self.assertFalse(self.vermelho(self.cor(marca(), x=300)))
        self.assertFalse(self.vermelho(self.cor(marca(at="vector.create(0, 0, 0.4)"))))

    def test_nao_pega_de_costas_nem_em_quem_recusa(self):
        self.assertFalse(self.vermelho(self.cor(marca(turn="vector.create(0, math.pi, 0)"))))
        self.assertFalse(self.vermelho(self.cor(marca() + "wall.stains = false")))

    def test_a_camada_maior_fica_por_cima(self):
        azul = "vector.create(0, 0, 1)"
        for camadas, espera in (((1, 0), "vermelho"), ((0, 1), "azul")):
            cor = self.cor(marca(decalLayer=camadas[0]) + marca(decalLayer=camadas[1], decalTint=azul))
            self.assertEqual("vermelho" if cor[0] > cor[2] else "azul", espera)

    def test_a_imagem_fica_em_pe(self):
        (self.pasta / "palco").mkdir()
        cores = {(0, 0): (255, 0, 0, 255), (1, 0): (0, 255, 0, 255), (0, 1): (0, 0, 255, 255), (1, 1): (0, 0, 0, 0)}
        (self.pasta / "palco/quatro.png").write_bytes(figura(2, 2, lambda x, y: cores[x, y]))
        pontos = self.palco(PAREDE + marca(decalImage='"quatro.png"', decalSize="vector.create(2, 2, 0.5)",
                                           decalTint="vector.one"))
        maior = lambda x, y: max(range(3), key=lambda c: pontos[y][x][c])
        self.assertEqual([maior(200, 95), maior(280, 95), maior(200, 175)], [0, 1, 2])
        canto = pontos[175][280]
        self.assertLess(max(canto) - min(canto), 5)

    def test_o_relevo_muda_a_luz(self):
        (self.pasta / "palco").mkdir()
        (self.pasta / "palco/torto.png").write_bytes(figura(2, 2, lambda x, y: (255, 128, 128, 255)))
        liso = self.cor(marca(decalTint="vector.one"))
        torto = self.cor(marca(decalTint="vector.one", decalRelief='"torto.png"'))
        self.assertGreater(liso[0], torto[0] + 60)

    def test_muitas_de_uma_vez(self):
        objeto = PAREDE + "for i = 0, 99 do " + marca(
            at="vector.create((i % 10 - 4.5) * 0.4, (i // 10 - 4.5) * 0.4, 0)",
            decalSize="vector.create(0.2, 0.2, 0.5)") + "end"
        pontos = self.palco(objeto)
        for i in range(100):
            x, y = 240 + (i % 10 - 4.5) * 27, 135 - (i // 10 - 4.5) * 27
            self.assertTrue(self.vermelho(pontos[int(y)][int(x)]), i)


if __name__ == "__main__":
    unittest.main()
