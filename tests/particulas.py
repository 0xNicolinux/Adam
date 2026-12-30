"""As partículas fazem sombra, batem nas coisas e seguem a curva de quem as solta.

Roda sem abrir janela, com a validação do Vulkan ligada.
"""
import unittest

from malhas import le_png
from quadro import Quadro

# Vista de cima, sem perspectiva: 8 m de altura, 480 por 270. Cada metro são 33,75 pontos.
CENA = """local v = vector.create
return {{ start = function()
state.eye = v(0, 10, 0) state.toward = v(0, 0, -0.001) state.lens = 0 state.span = 8 state.occlusion = 0 state.contactShadow = 0
state.sunFrom = v({sol}) state.sunLight = v(1, 1, 1) state.skyLight = v(0.05, 0.05, 0.05) state.groundLight = v(0.05, 0.05, 0.05)
state.backdrop = v(0, 0, 0) state.rebound = 0 state.antialias = false
{objeto}
end, step = function() end }}"""
CHAO = ' spawn("look", { model = "box", at = v(0, -0.1, 0), scale = v(20, 0.2, 20), tint = v(0.6, 0.6, 0.6) })'


class Particulas(Quadro):
    def cena(self, objeto, sol="0, 1, 0", passos=60):
        jogo = self.jogo(CENA.format(objeto=objeto, sol=sol))
        return le_png(self.foto(jogo, "--headless", "--steps", passos, "--show", "surfaces"))[2]

    def pontos(self, imagem, teste):
        return [(x, y) for y in range(0, 270, 2) for x in range(0, 480, 2) if teste(imagem[y][x])]

    def test_fumaca_faz_sombra_e_faisca_nao(self):
        # Parada a 2 m do chão, com o sol a 45 graus: a sombra cai 2 m para a esquerda.
        fumaca = CHAO + """ spawn("emitter", { emitFrom = -10, at = v(1, 2, 0), birthArea = v(0.4, 0, 0.4), emitRate = 60, lifetime = 1,
launch = v(0, 0, 0), scatter = v(0, 0, 0), sizeStart = 1, sizeEnd = 1, density = 0.6 """
        limpo = self.cena(CHAO, "0.7, 0.7, 0")
        sombra = self.cena(fumaca + "})", "0.7, 0.7, 0")
        faisca = self.cena(fumaca + ", additive = 1 })", "0.7, 0.7, 0")
        x, y = 240 - 34, 135
        self.assertLess(sombra[y][x][0], limpo[y][x][0] * 0.6)
        self.assertGreater(faisca[y][x][0], limpo[y][x][0] * 0.95)
        self.assertGreater(sombra[y][x - 100][0], limpo[y][x - 100][0] * 0.95)

    def test_param_ou_quicam_onde_batem(self):
        # Verdes, caem de lado sobre uma mesa de 2 m. Visto de frente: a altura é a da imagem.
        queda = """ state.eye = v(0, 1, 10) state.toward = v(0, 1, 0)
spawn("body", {{ kind = "fixed", at = v(0, 0.5, 0), size = v(3, 1, 3) }})
spawn("emitter", {{ emitFrom = -10, at = v(0, 3, 0), birthArea = v(1, 0, 0), emitRate = 60, lifetime = 3, launch = v(0, 0, 0),
scatter = v(0, 0, 0), pull = 9.8, sizeStart = 0.1, sizeEnd = 0.1, additive = 1, emitGlow = 2, ricochet = {ricochet} }})"""
        def alturas(ricochet):
            verdes = self.pontos(self.cena(queda.format(ricochet=ricochet)), lambda cor: cor[1] > 60)
            return [1 + (135 - y) / 33.75 for _, y in verdes]
        atravessa, gruda = alturas(-1), alturas(0)
        self.assertLess(min(atravessa), 0)
        self.assertGreater(min(gruda), 0.9)
        # Paradas, elas se juntam no alto da mesa.
        self.assertGreater(sum(a < 1.15 for a in gruda), 10)
        quica = alturas(0.8)
        self.assertGreater(min(quica), 0.9)
        self.assertGreater(sum(1.3 < a < 2.2 for a in quica), sum(1.3 < a < 2.2 for a in gruda))

    def test_o_rastro_segue_a_curva(self):
        # Quem solta anda em um círculo de 2 m; as partículas ficam onde nasceram. Todas têm de estar no círculo.
        roda = """ spawn("emitter", { emitFrom = -10, at = v(2, 0, 0), emitRate = 60, lifetime = 2, launch = v(0, 0, 0), scatter = v(0, 0, 0),
sizeStart = 0.15, sizeEnd = 0.15, additive = 1, emitGlow = 2, drift = v(0, 0, -4), veer = v(0, 2, 0) })"""
        acesos = self.pontos(self.cena(roda), lambda cor: cor[1] > 60)
        longe = [((x - 240) ** 2 + (y - 135) ** 2) ** 0.5 / 33.75 for x, y in acesos]
        self.assertGreater(len(acesos), 60)
        self.assertGreater(min(longe), 1.8)
        self.assertLess(max(longe), 2.2)
        # E ele dá mais de meia volta.
        self.assertTrue(any(x < 200 for x, _ in acesos))


if __name__ == "__main__":
    unittest.main()
