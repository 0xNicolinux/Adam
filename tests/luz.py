"""A luz que rebate de uma coisa na outra, e o céu que só ilumina quem o vê.

Roda sem abrir janela, com a validação do Vulkan ligada.
"""
import unittest

from malhas import le_png
from quadro import Quadro

# Um quarto fechado de 4 m, com a câmera dentro. {objeto} pode abrir uma parede ou acender algo.
QUARTO = """local v = vector.create
local function box(at, scale, tint, glow) return spawn("look",
  {{ model = "box", at = at, scale = scale, tint = tint or v(0.8, 0.8, 0.8), glow = glow or 0 }}) end
return {{ start = function()
state.eye = v(0, 1.2, 1.6) state.toward = v(0, 0.9, 0) state.lens = 60 state.occlusion = 0 state.contactShadow = 0
state.sunFrom = v(0.8, 0.6, 0) state.sunLight = v(0, 0, 0) state.skyLight = v(0, 0, 0) state.groundLight = v(0, 0, 0)
box(v(0, -0.15, 0), v(4.6, 0.3, 4.6)) box(v(0, 2.65, 0), v(4.6, 0.3, 4.6))
box(v(0, 1.25, -2.15), v(4.6, 2.5, 0.3)) box(v(0, 1.25, 2.15), v(4.6, 2.5, 0.3)) box(v(2.15, 1.25, 0), v(0.3, 2.5, 4))
{objeto}
end, step = function() end }}"""
ESQUERDA = "box(v(-2.15, 1.25, 0), v(0.3, 2.5, 4), {cor})"


class Luz(Quadro):
    def quarto(self, objeto, *args):
        jogo = self.jogo(QUARTO.format(objeto=objeto))
        return le_png(self.foto(jogo, "--headless", "--steps", 30, "--show", "surfaces", *args))[2]

    def media(self, pontos, x, y, lado=12):
        """A cor média de um quadrado da imagem."""
        area = [pontos[j][i] for j in range(y - lado, y + lado) for i in range(x - lado, x + lado)]
        return [sum(cor[c] for cor in area) / len(area) for c in range(3)]

    def test_quarto_fechado_fica_escuro(self):
        # Lá fora há céu e sol fortes. Sem a luz rebatida, o céu chega a todo lugar.
        fora = ESQUERDA.format(cor="nil") + " state.sunLight = v(4, 4, 4) state.skyLight = v(1, 1, 1) "
        fora += "state.groundLight = v(1, 1, 1) "
        for x, y in ((240, 60), (240, 230), (100, 100), (380, 100)):
            with self.subTest((x, y)):
                self.assertLess(self.media(self.quarto(fora), x, y)[0], 70)
                self.assertGreater(self.media(self.quarto(fora + "state.rebound = 0"), x, y)[0], 180)

    def test_sol_do_telhado_nao_entra_no_salao(self):
        # Um salão fechado de 14 m, com as paredes entrando no telhado fino: ali os blocos são maiores que ele.
        salao = """state.sunLight = v(9, 8, 6) state.sunFrom = v(0.6, 0.6, -0.3)
box(v(0, -0.1, -20), v(14, 0.2, 14)) box(v(0, 5.1, -20), v(14, 0.2, 14))
box(v(-7, 2.55, -20), v(0.3, 5.1, 14)) box(v(7, 2.55, -20), v(0.3, 5.1, 14))
box(v(0, 2.55, -27), v(14, 5.1, 0.3)) box(v(0, 2.55, -13), v(14, 5.1, 0.3))
state.eye = v(-5, 1.7, -15) state.toward = v(1.4, 1.7, -21.5)"""
        pontos = self.quarto(salao)
        claros = [cor for linha in pontos[::4] for cor in linha[::4] if max(cor) > 60]
        self.assertLess(len(claros), 40)

    def test_parede_fora_da_tela_tinge_as_outras(self):
        # A lâmpada só alcança a parede da esquerda, que a câmera não vê.
        lampada = ' spawn("lamp", { at = v(-1.4, 1.6, 1.2), reach = 1.1, power = 6 })'
        cores = {}
        for nome, cor in (("vermelha", "v(0.9, 0.05, 0.05)"), ("azul", "v(0.05, 0.05, 0.9)")):
            cores[nome] = self.media(self.quarto(ESQUERDA.format(cor=cor) + lampada), 240, 80)
        self.assertGreater(cores["vermelha"][0], cores["vermelha"][2] * 1.5)
        self.assertGreater(cores["azul"][2], cores["azul"][0] * 1.5)
        sem = self.media(self.quarto(ESQUERDA.format(cor="v(0.9, 0.05, 0.05)") + lampada + " state.rebound = 0"), 240, 80)
        self.assertLess(max(sem), 2)

    def test_o_que_brilha_ilumina_em_volta(self):
        placa = ESQUERDA.format(cor="nil") + " box(v(1.2, 0.5, -1.4), v(0.5, 0.5, 0.5), v(0.2, 1, 0.2), {brilho})"
        aceso, apagado = (self.media(self.quarto(placa.format(brilho=b)), 240, 200) for b in (6, 0))
        self.assertLess(max(apagado), 2)
        self.assertGreater(aceso[1], 25)
        self.assertGreater(aceso[1], aceso[0] * 1.5)

    def test_a_sombra_da_lampada_segue_o_que_muda(self):
        # O que está parado não é desenhado de novo na sombra: depois de um salto, tem de sair igual a quem nasceu ali.
        cena = """state.sunLight = vector.zero
spawn("look", { model = "box", at = vector.create(0, 0, -1.5), scale = vector.create(9, 9, 1) })
state.thing = spawn("look", { model = "box", at = vector.create(%s, 0, 0.5), scale = vector.create(0.4, 0.4, 0.4) })
spawn("lamp", { at = vector.create(%s, 0, 3), reach = 9, power = 9 })"""
        parado = self.quadros(cena % ("0.6", "0"), "", 40)[-1]
        salta = "if frame() == 4 then state.thing.at = vector.create(0.6, 0, 0.5) end"
        andou = self.quadros(cena % ("-0.6", "0"), salta, 40)
        self.assertNotEqual(andou[2], parado)
        for y in range(0, 270, 9):
            for x in range(0, 480, 8):
                self.assertAlmostEqual(andou[-1][y][x][0], parado[y][x][0], delta=3)

    def test_lampada_atras_da_camera_clareia_a_frente(self):
        # Ela só alcança a parede de trás; o que chega à da frente rebateu lá.
        atras = ESQUERDA.format(cor="nil") + ' state.eye = v(0, 1.2, 0.4) spawn("lamp", { at = v(0, 1.2, 1.6), reach = 1, power = 9 })'
        self.assertGreater(self.media(self.quarto(atras), 240, 100)[0], 25)

    def test_luz_que_acende_rebate_logo(self):
        # Uma luz indireta de repente: em um quarto de segundo já está perto do que vai ser.
        regras = QUARTO.format(objeto=ESQUERDA.format(cor="nil")).replace("step = function() end", '''step = function()
if frame() == 40 then spawn("lamp", { at = v(-1.4, 1.6, 1.2), reach = 1.1, power = 6 }) end end''')
        jogo = self.jogo(regras)
        cedo, tarde = (self.media(le_png(self.foto(jogo, "--headless", "--steps", n, "--show", "surfaces"))[2], 240, 100)[0]
                       for n in (55, 160))
        self.assertGreater(tarde, 40)
        self.assertGreater(cedo, tarde * 0.8)

    def test_o_que_o_shader_do_jogo_acende_ilumina_em_volta(self):
        (self.pasta / "palco").mkdir()
        (self.pasta / "palco/brasa.slang").write_text(
            "void surface(inout Paint paint, Spot spot) { paint.glow = float3(0, 6, 0); }", encoding="utf8")
        placa = ESQUERDA.format(cor="nil") + ' local b = box(v(1.2, 0.5, -1.4), v(0.5, 0.5, 0.5)) b.shader = "brasa.slang"'
        aceso = self.media(self.quarto(placa), 240, 200)
        self.assertGreater(aceso[1], 25)
        self.assertGreater(aceso[1], aceso[0] * 1.5)

    def test_janela_pequena_deixa_entrar_a_luz_do_ceu(self):
        # Uma janela de meio metro na parede da esquerda, num quarto de paredes claras.
        ceu = " state.skyLight = v(6, 6, 6) state.groundLight = v(6, 6, 6) "
        janela = "".join(f"box(v(-2.15, {y}, {z}), v(0.3, {a}, {c}))" for y, z, a, c in (
            (0.5, 0, 1, 4), (2, 0, 1, 4), (1.25, -1.125, 0.5, 1.75), (1.25, 1.125, 0.5, 1.75)))
        pontos = self.quarto(janela + ceu)
        # Os raios do quarto inteiro passam dela por acaso: antes, só um terço da luz entrava. Na placa dá 30 e pouco, e
        # sem placa, meio tom a menos.
        for x, y in ((240, 60), (240, 230), (380, 100), (100, 100)):
            with self.subTest((x, y)):
                self.assertGreater(self.media(pontos, x, y)[0], 25)

    def test_nao_treme(self):
        # Entre um quadro e o seguinte, uma parede iluminada só por rebatida quase não muda.
        lampada = ESQUERDA.format(cor="nil") + ' spawn("lamp", { at = v(-1.4, 1.6, 1.2), reach = 1.1, power = 6 })'
        antes, depois = (self.quarto(lampada, "--steps", n) for n in (30, 31))
        diferencas = [abs(antes[y][x][0] - depois[y][x][0]) for y in range(40, 120) for x in range(140, 340)]
        self.assertGreater(self.media(antes, 240, 80)[0], 20)
        self.assertLessEqual(max(diferencas), 3)


if __name__ == "__main__":
    unittest.main()
