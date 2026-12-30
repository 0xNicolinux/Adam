"""O que é polido reflete a cena, o céu e as lâmpadas, e o metal só tem reflexo.

Roda sem abrir janela, com a validação do Vulkan ligada.
"""
import unittest

from malhas import figura, le_png
from quadro import Quadro

# Um piso visto de cima, sem sol, com uma parede acesa no fundo. {objeto} muda ou acrescenta coisas.
SALA = """local v = vector.create
return {{ start = function()
state.eye = v(0, 1.5, 5) state.toward = v(0, 0.5, 0) state.lens = 45 state.occlusion = 0 state.contactShadow = 0
state.sunLight = v(0, 0, 0) state.skyLight = v(0, 0, 0) state.groundLight = v(0, 0, 0) state.backdrop = v(0, 0, 0)
state.rebound = {rebound}
local floor = spawn("look", {{ model = "box", at = v(0, -0.1, 0), scale = v(8, 0.2, 8), tint = v(0.05, 0.05, 0.05), gloss = 1 }})
{objeto}
end, step = function() end }}"""
PAREDE = 'spawn("look", { model = "box", at = v(0, 1, -2), scale = v(3, 2, 0.2), tint = v(1, 0.1, 0.1), glow = 1 })'
CHAO = (240, 190)  # um ponto do piso que reflete a parede


class Reflexos(Quadro):
    def sala(self, objeto, *args, rebound=0):
        jogo = self.jogo(SALA.format(objeto=objeto, rebound=rebound))
        return le_png(self.foto(jogo, "--headless", "--steps", 20, "--show", "surfaces", *args))[2]

    def ponto(self, pontos, x, y):
        return pontos[y][x]

    def test_piso_polido_mostra_a_parede(self):
        espelho = self.ponto(self.sala(PAREDE), *CHAO)
        self.assertGreater(espelho[0], 40)
        self.assertGreater(espelho[0], espelho[2] * 2)
        fosco = self.ponto(self.sala(PAREDE + " floor.gloss = 0"), *CHAO)
        self.assertLess(max(fosco), 5)

    def test_metal_reflete_da_propria_cor(self):
        parede = PAREDE.replace("v(1, 0.1, 0.1)", "v(1, 1, 1)")
        dourado = self.ponto(self.sala(parede + " floor.metal = 1 floor.tint = v(1, 0.7, 0.2)"), *CHAO)
        comum = self.ponto(self.sala(parede), *CHAO)
        self.assertGreater(dourado[0], dourado[1] + 10)
        self.assertGreater(dourado[1], dourado[2] + 30)
        self.assertGreater(dourado[0], comum[0] + 60)
        self.assertLess(max(comum) - min(comum), 5)

    def test_imagem_de_acabamento_diz_onde_e_metal(self):
        # À esquerda, metal polido; à direita, plástico fosco.
        (self.pasta / "palco").mkdir()
        figura_ = figura(2, 1, lambda x, _: (0, 0, 255, 255) if x == 0 else (0, 255, 0, 255))
        (self.pasta / "palco/meio.png").write_bytes(figura_)
        placa = (' spawn("look", { at = v(0, 1, 0), scale = v(2, 2, 1), finish = "meio.png" })'
                 ' spawn("look", { model = "box", at = v(0, 1, 9), scale = v(9, 9, 0.2), tint = v(0.2, 1, 0.2), glow = 1 })')
        pontos = self.sala(placa, rebound=1)
        self.assertGreater(pontos[110][200][1], 100)
        self.assertLess(pontos[110][280][1], pontos[110][200][1] - 40)

    def test_o_que_esta_fora_da_tela_tambem_aparece(self):
        # Uma parede verde atrás da câmera, em uma bola de espelho.
        bola = (' spawn("look", { model = "sphere", at = v(0, 1, 0), scale = v(2, 2, 2), gloss = 1, metal = 1 })'
                ' spawn("look", { model = "box", at = v(0, 1, 9), scale = v(9, 9, 0.2), tint = v(0.1, 1, 0.1), glow = 1 })')
        com, sem = (self.ponto(self.sala(bola, "--no-rays", rebound=r), 240, 110) for r in (1, 0))
        self.assertGreater(com[1], 100)
        self.assertGreater(com[1], com[0] * 1.5)
        self.assertLess(max(sem), 5)

    def test_raios_mostram_nitido_o_que_esta_atras_da_camera(self):
        # Um espelho de frente e, atrás da câmera, uma parede verde ao lado de uma vermelha. Acima delas, um vazado.
        (self.pasta / "palco").mkdir()
        vazado = figura(2, 1, lambda x, _: (0, 0, 0, 0) if x == 0 else (255, 255, 255, 255))
        (self.pasta / "palco/vazado.png").write_bytes(vazado)
        cena = (' floor.gloss = 0'
                ' spawn("look", { model = "box", at = v(0, 1.5, 0), scale = v(4, 3, 0.1), gloss = 1, metal = 1 })'
                ' spawn("look", { model = "box", at = v(-4, 0.5, 8), scale = v(8, 1.6, 0.2), tint = v(0.1, 1, 0.1), glow = 1 })'
                ' spawn("look", { model = "box", at = v(4, 0.5, 8), scale = v(8, 1.6, 0.2), tint = v(1, 0.1, 0.1), glow = 1 })'
                ' spawn("look", { at = v(0, 2.3, 8), scale = v(6, 2, 1), image = "vazado.png", glow = 1 })')
        if "cena dos raios" not in self.roda(self.jogo(SALA.format(objeto=cena, rebound=0)), "--headless", "--steps", 2, "--times").stdout:
            self.skipTest("esta placa não segue raios")
        pontos = self.sala(cena)
        verde, vermelho = pontos[95][200], pontos[95][280]
        self.assertGreater(verde[1], verde[0] + 100)
        self.assertGreater(vermelho[0], vermelho[1] + 100)
        divisa = [x for x in range(200, 281) if 40 < pontos[95][x][0] < 160 and 40 < pontos[95][x][1] < 160]
        self.assertLessEqual(len(divisa), 3)
        # O lado vazado não aparece, nem escurece.
        cheio, vazio = pontos[45][270], pontos[45][210]
        self.assertGreater(min(cheio), 100)
        self.assertLess(max(vazio), 5)
        self.assertLess(max(self.sala(cena, "--no-rays")[95][200]), 5)

    def test_lampada_brilha_no_polido(self):
        cena = ' spawn("lamp", { at = v(0, 1.2, -1), power = 1, reach = 5 }) floor.tint = v(0, 0, 0) floor.gloss = '
        polido, fosco = (max(p[0] for linha in self.sala(cena + g) for p in linha) for g in ("0.8", "0"))
        self.assertGreater(polido, 150)
        self.assertLess(fosco, 5)

    def test_vidro_reflete_por_cima_do_que_mostra(self):
        vidro = (' spawn("look", { at = v(0, 1, 0), scale = v(2, 2, 1), tint = v(0, 0, 0), opacity = 0.1, gloss = %s })'
                 ' state.backdrop = v(0.5, 0.5, 0.5)')
        com, sem = (self.ponto(self.sala(vidro % g), 240, 110)[0] for g in ("1", "0"))
        self.assertGreater(com, sem + 3)

    def test_parado_nao_treme(self):
        cena = PAREDE + " floor.gloss = 0.7"
        antes, depois = (self.sala(cena, "--steps", n) for n in (30, 31))
        diferencas = [abs(antes[y][x][0] - depois[y][x][0]) for y in range(150, 230) for x in range(120, 360)]
        self.assertLessEqual(max(diferencas), 4)


if __name__ == "__main__":
    unittest.main()
