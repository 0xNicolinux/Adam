"""A água parada tinge pela fundura, reflete, ondula, faz espuma na beira e serve vista de lado e por dentro.

Roda sem abrir janela, com a validação do Vulkan ligada.
"""
import unittest

from malhas import le_png
from quadro import Quadro

# Um tanque com fundo branco a 2 m, visto de cima. {objeto} muda ou acrescenta coisas.
TANQUE = """local v = vector.create
return {{ start = function()
state.eye = v(0, 6, 5) state.toward = v(0, 0, 0) state.lens = 45 state.occlusion = 0 state.contactShadow = 0 state.rebound = 0
state.sunFrom = v(0, 1, 0) state.sunLight = v(0, 0, 0) state.skyLight = v(0.8, 0.8, 0.8) state.groundLight = state.skyLight
state.backdrop = v(0, 0, 0)
spawn("look", {{ model = "box", at = v(0, -2.1, 0), scale = v(30, 0.2, 30) }})
local pool = spawn("pool", {{ poolSize = v(4, 2, 4), poolWaves = 0, poolColor = v(0.05, 0.2, 0.8), poolClear = 2, poolFoam = 0 }})
{objeto}
end, step = function() end }}"""
MEIO, FORA = (240, 135), (20, 135)


class Agua(Quadro):
    def tanque(self, objeto="", *args, modelo=TANQUE):
        jogo = self.jogo(modelo.format(objeto=objeto))
        return le_png(self.foto(jogo, "--headless", "--steps", 20, "--show", "surfaces", *args))[2]

    def cor(self, objeto="", ponto=MEIO):
        return self.tanque(objeto)[ponto[1]][ponto[0]][:3]

    def test_tinge_dentro_e_nao_fora(self):
        dentro, fora = self.cor(), self.cor(ponto=FORA)
        self.assertGreater(dentro[2], dentro[0] + 40)
        self.assertLess(max(fora) - min(fora), 5)

    def test_mais_funda_tinge_mais(self):
        fundo, raso = (self.cor(f' spawn("look", {{ model = "box", at = v(0, {y}, 0), scale = v(3, 0.2, 3) }})') for y in (-1.8, -0.3))
        self.assertGreater(raso[0], fundo[0] + 40)

    def test_transparente_tinge_pela_propria_fundura(self):
        placa = ' spawn("look", {{ model = "box", at = v(0, {}, 0), scale = v(3, 0.1, 3), opacity = 0.9 }})'
        fundo, raso = (self.cor(placa.format(y)) for y in (-1.7, -0.3))
        self.assertGreater(raso[0], fundo[0] + 40)

    def test_reflete_o_que_esta_em_volta(self):
        parede = ' spawn("look", { model = "box", at = v(0, 3, -2.4), scale = v(6, 6, 0.4), tint = v(1, 0.05, 0.05), glow = 2 })'
        olhar = " state.eye = v(0, 0.8, 5) state.skyLight = v(0, 0, 0) state.groundLight = state.skyLight"
        com, sem = (self.cor(olhar + p, (240, 125)) for p in (parede, ""))
        self.assertGreater(com[0], sem[0] + 30)
        self.assertGreater(com[0], com[2] + 20)

    def test_as_ondas_e_os_aneis_mexem_a_agua(self):
        def variados(objeto):
            pontos = self.tanque(" state.sunLight = v(2, 2, 2) " + objeto)
            return len({pontos[y][x] for y in range(90, 180, 3) for x in range(190, 290, 3)})
        liso = variados("")
        self.assertGreater(variados("pool.poolWaves = 0.08"), liso * 2)
        self.assertGreater(variados(' spawn("waterRing", { ringFrom = 0, ringHeight = 0.2 })'), liso * 2)

    def test_com_o_mundo_redondo_o_mar_desce_ate_o_horizonte(self):
        # Um mar que passa de qualquer horizonte e um muro a 300 m, com a base nele.
        mar = """local v = vector.create
return {{ start = function()
state.eye = v(0, 60, 0) state.toward = v(0, 60, -10) state.lens = 45 state.occlusion = 0 state.contactShadow = 0 state.rebound = 0
state.sunLight = v(0, 0, 0) state.skyLight = v(0.8, 0.8, 0.8) state.groundLight = state.skyLight state.backdrop = v(0.9, 0, 0)
spawn("pool", {{ at = v(0, 0, -19000), poolSize = v(40000, 5, 40000), poolWaves = 0, poolColor = v(0.05, 0.6, 0.1), poolClear = 1, poolFoam = 0 }})
spawn("look", {{ model = "box", at = v(0, 20, -300), scale = v(20, 40, 2), tint = v(0.05, 0.05, 1), glow = 1 }})
{objeto}
end, step = function() end }}"""
        def olha(raio):
            pontos = self.tanque(f"state.worldRadius = {raio}", modelo=mar)
            borda = lambda x: next(y for y in range(270) if pontos[y][x][1] > 30)
            muro = [y for y in range(270) if pontos[y][240][2] > max(pontos[y][240][:2]) + 60]
            return borda(200), borda(5), min(muro), max(muro)
        plano, redondo = olha(0), olha(8000)
        # A 60 m de altura, com 8 km de raio, o horizonte fica 7 graus abaixo dos olhos: uns 40 dos 270 pontos.
        self.assertLess(abs(plano[0] - plano[1]), 3)
        self.assertGreater(redondo[0], plano[0] + 25)
        self.assertGreater(redondo[1], redondo[0] + 5, "o horizonte não é curvo")
        # O muro baixa 5,6 m, uns 6 pontos, junto com a água em que está.
        for antes, depois in zip(plano[2:], redondo[2:]):
            self.assertTrue(4 <= depois - antes <= 9, (plano, redondo))

    def test_espuma_so_na_agua_rasa(self):
        laje = ' spawn("look", { model = "box", at = v(0, -0.12, 0), scale = v(3, 0.2, 3), tint = v(0, 0, 0) })'
        def claros(espuma):
            pontos = self.tanque(laje + f" pool.poolFoam = {espuma}")
            return sum(min(pontos[y][x][:3]) > 120 for y in range(100, 170) for x in range(200, 280))
        self.assertEqual(claros(0), 0)
        self.assertGreater(claros(0.1), 300)

    def test_de_lado_a_linha_da_agua_fica_no_lugar(self):
        # Sem perspectiva, 4 m em 270 pontos: a água vai do meio da tela para baixo.
        pontos = self.tanque(" state.eye = v(0, 0, 9) state.toward = v(0, 0, 0) state.lens = 0 state.span = 4")
        self.assertLess(max(pontos[120][240]), 5)
        self.assertGreater(pontos[150][240][2], 40)
        self.assertGreater(pontos[150][240][2], pontos[150][240][0] + 20)

    def test_com_a_camera_dentro(self):
        dentro = self.cor(" state.eye = v(0, -1, 1.8) state.toward = v(0, -1.2, 0)")
        self.assertGreater(dentro[2], dentro[0] + 40)

    def test_as_regras_veem_a_agua_que_se_desenha(self):
        # Bolinhas postas pelas regras a 4 cm da superfície: as de fora aparecem, as de dentro somem.
        vermelhos = {}
        for lado in (0.04, -0.04):
            regras = f"""local v = vector.create
return {{ start = function()
state.eye = v(0, 8, 0.01) state.toward = v(0, 0, 0) state.lens = 0 state.span = 4.4
state.skyLight = v(0.5, 0.5, 0.5) state.backdrop = v(0, 0, 0) state.rebound = 0
spawn("pool", {{ poolSize = v(8, 2, 4), poolWaves = 0.3, poolWaveSize = 3, poolWind = v(1, 0, 0.4), poolFlow = v(0.5, 0, 0), poolClear = 0.002, poolFoam = 0 }})
spawn("waterRing", {{ at = v(1, 0, 0), ringHeight = 0.2, ringFrom = 0.4 }})
for x = -3, 3 do for z = -1.5, 1.5 do
spawn("look", {{ model = "sphere", at = v(x, 0, z), scale = vector.one * 0.06, tint = v(1, 0, 0), glow = 9 }}) end end
end, step = function() for _, ball in each("look") do
local at = v(ball.at.x, 0, ball.at.z) ball.at = at + v(0, assert(waves.depth(at)) + {lado}, 0) end end }}"""
            pontos = le_png(self.foto(self.jogo(regras), "--headless", "--steps", 70, "--show", "surfaces"))[2]
            vermelhos[lado] = sum(r > 150 and g < 90 and b < 90 for linha in pontos for r, g, b in linha)
        self.assertGreater(vermelhos[0.04], 150)
        self.assertLess(vermelhos[-0.04], vermelhos[0.04] * 0.05, vermelhos)

    def test_o_transparente_dentro_da_agua_aparece(self):
        claro = " state.skyLight = v(0.9, 0.9, 0.9) pool.poolClear = 6"
        vidro = ' spawn("look", { model = "box", at = v(0, %s, 0), scale = v(3, 0.3, 3), tint = v(1, 0.05, 0.05), opacity = 0.8 })'
        sem = self.cor(claro)
        dentro, fora = self.cor(claro + vidro % -0.6), self.cor(claro + vidro % 0.6)
        for cor in (dentro, fora):
            self.assertGreater(cor[0] - cor[2], sem[0] - sem[2] + 60)
        self.assertGreater(fora[0], dentro[0] + 5)  # a água por cima o escurece

    def test_uma_agua_atras_da_outra(self):
        # Dois tanques vistos de lado: pelo da frente, azul, ainda se vê o de trás, vermelho.
        lado = (" state.eye = v(0, -1, 9) state.toward = v(0, -1, 0) state.skyLight = v(1.2, 1.2, 1.2) pool.poolClear = 8"
                ' spawn("look", { model = "box", at = v(0, 0, -9), scale = v(30, 30, 0.2) })')
        atras = (' spawn("pool", { at = v(0, 0, -5), poolSize = v(4, 2, 2), poolWaves = 0, poolColor = v(0.9, 0.05, 0.05), '
                 "poolClear = 0.5, poolFoam = 0 })")
        sem, com = self.cor(lado), self.cor(lado + atras)
        self.assertGreater(com[0] - com[2], sem[0] - sem[2] + 40)

    def test_a_lampada_ilumina_a_agua(self):
        noite = " state.skyLight = v(0, 0, 0) state.groundLight = state.skyLight"
        acesa = self.cor(noite + ' spawn("lamp", { at = v(0, 0.6, 0), power = 6, reach = 3 })')
        self.assertGreater(acesa[2], self.cor(noite)[2] + 40)


if __name__ == "__main__":
    unittest.main()
