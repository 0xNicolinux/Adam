"""A neblina cobre o que está longe, desenha os feixes do sol e das lâmpadas, e para onde mandam.

Roda sem abrir janela, com a validação do Vulkan ligada.
"""
import unittest

from malhas import le_png
from quadro import Quadro

# Uma placa branca que brilha, a 10 m, diante de um fundo preto. {objeto} muda ou acrescenta coisas.
CENA = """local v = vector.create
return {{ start = function()
state.eye = v(0, 1, 5) state.toward = v(0, 1, 0) state.lens = 45 state.occlusion = 0 state.contactShadow = 0
state.sunFrom = v(0, 1, 0) state.sunLight = v(0, 0, 0) state.skyLight = v(0, 0, 0) state.groundLight = v(0, 0, 0)
state.backdrop = v(0, 0, 0) state.mistSight = 10 state.rebound = 0
{objeto}
end, step = function() end }}"""
PLACA = ' spawn("look", { model = "box", at = v(0, 1, -5.1), scale = v(3, 3, 0.2), tint = v(0, 0, 0), glow = 1 }).tint = v(0.5, 0.5, 0.5)'
MEIO = (240, 135)


class Neblina(Quadro):
    def cena(self, objeto, *args, modelo=CENA):
        jogo = self.jogo(modelo.format(objeto=objeto))
        return le_png(self.foto(jogo, "--headless", "--steps", 20, "--show", "surfaces", *args))[2]

    def valor(self, objeto, ponto=MEIO, **mais):
        return max(self.cena(objeto, **mais)[ponto[1]][ponto[0]])

    def test_cobre_conforme_a_distancia(self):
        limpa = self.valor(PLACA + " state.mistSight = 0")
        longe = self.valor(PLACA)
        perto = self.valor(PLACA.replace("-5.1", "2.5").replace("v(3, 3", "v(1, 1"))
        self.assertGreater(limpa, perto)
        self.assertGreater(perto, longe + 20)

    def test_o_ceu_da_a_cor(self):
        ponto = self.cena(" state.skyLight = v(0.6, 0.6, 0.6) state.groundLight = state.skyLight state.mistColor = v(1, 0.5, 0.2)")
        vermelho, verde, azul = ponto[135][240][:3]
        self.assertGreater(vermelho, verde + 20)
        self.assertGreater(verde, azul + 20)

    def test_uma_laje_corta_o_sol(self):
        # O sol vem de cima; a laje cobre a metade esquerda.
        sol = " state.sunLight = v(3, 3, 3)"
        laje = sol + ' spawn("look", { model = "box", at = v(-10, 6, 0), scale = v(20, 0.2, 60) })'
        aberto, coberto = self.cena(sol), self.cena(laje)
        self.assertGreater(aberto[135][100][0], 40)
        self.assertLess(coberto[135][100][0], aberto[135][100][0] / 4)
        self.assertGreater(coberto[135][380][0], aberto[135][380][0] * 0.8)

    def test_um_feixe_fino_aparece_no_lugar(self):
        # Um furo de 4 cm por 1 m em uma laje, com o sol a pino: no ar, um feixe mais fino que uma caixinha.
        lajes = [(-10.02, 0, 20, 60), (10.02, 0, 20, 60), (0, 15.5, 1, 30), (0, -15.5, 1, 30)]
        furo = " state.sunLight = v(8, 8, 8)" + "".join(
            f' spawn("look", {{ model = "box", at = v({x}, 4, {z}), scale = v({a}, 0.2, {b}) }})' for x, z, a, b in lajes)
        linha = [cor[0] for cor in self.cena(furo, "--size", "1440x810")[600]]
        meio = max(linha[716:725])
        for x in (705, 735):  # a uma caixinha dali já não há feixe
            self.assertGreater(meio, linha[x] + 18)

    def test_quem_passa_correndo_nao_deixa_rastro_no_ar(self):
        # Uma placa anda para a direita e faz sombra no ar. Onde ela já não está, ele é como se ela nunca tivesse passado.
        correndo = CENA.replace("step = function() end", """step = function()
for _, one in each("look") do one.at = v(-4 + frame() * 0.2, 3.2, 0) end end""")
        sol = " state.sunLight = v(3, 3, 3)"
        livre = self.cena(sol)
        com = self.cena(sol + ' spawn("look", { model = "box", at = v(-4, 3.2, 0), scale = v(1, 0.1, 40) })', modelo=correndo)
        self.assertLess(com[180][240][0], livre[180][240][0] * 0.6)
        self.assertGreater(com[180][60][0], livre[180][60][0] * 0.9)

    def test_a_lampada_acende_o_ar_em_volta(self):
        pontos = self.cena(' spawn("lamp", { at = v(0, 1, 0), power = 4, reach = 4 })')
        self.assertGreater(pontos[135][240][0], pontos[135][360][0] + 30)

    def test_acima_do_topo_nao_ha(self):
        pontos = self.cena(" state.skyLight = v(1, 1, 1) state.groundLight = state.skyLight state.mistTop = 0.6 state.mistFade = 0.1")
        self.assertLess(max(pontos[20][240]), 3)
        self.assertGreater(max(pontos[250][240]), 60)

    def test_um_pedaco_fica_no_lugar(self):
        nuvem = (" state.skyLight = v(1, 1, 1) state.groundLight = state.skyLight state.mistSight = 0"
                 ' spawn("fog", { at = v(-1.5, 1, 0), fogSize = v(1.5, 1.5, 1.5), fogSight = 0.5 })')
        pontos = self.cena(nuvem)
        self.assertGreater(pontos[135][142][0], 60)
        self.assertLess(pontos[135][338][0], 3)

    def test_sem_perspectiva_tambem(self):
        plano = " state.lens = 0 state.span = 4 state.skyLight = v(1, 1, 1) state.groundLight = state.skyLight"
        self.assertGreater(self.valor(plano), 40)
        self.assertLess(self.valor(plano + " state.mistSight = 0"), 3)

    def test_parada_nao_treme(self):
        cena = " state.sunLight = v(3, 3, 3) spawn(\"look\", { model = \"box\", at = v(-10, 6, 0), scale = v(20, 0.2, 60) })"
        antes, depois = (self.cena(cena, "--steps", n) for n in (40, 41))
        pior = max(abs(antes[y][x][0] - depois[y][x][0]) for y in range(0, 270, 3) for x in range(0, 480, 3))
        self.assertLessEqual(pior, 5)


if __name__ == "__main__":
    unittest.main()
