"""Os shaders do próprio jogo: cor, forma, sombra, tela inteira, e o erro que aponta a linha.

Roda sem abrir janela, com a validação do Vulkan ligada.
"""
import shutil
import subprocess
import unittest

from malhas import le_png
from quadro import EXE, PALCO, Quadro

PAREDE = ('spawn("look", { model = "box", at = vector.create(0, 0, -1.5), scale = vector.create(9, 9, 1), '
          'tint = vector.create(0.5, 0.5, 0.5) }) ')
MEIO = (240, 135)
VERDE = "void surface(inout Paint paint, Spot spot) { paint.color = spot.dialTint * spot.dials.x; }"


def pano(**campos):
    padrao = {"model": '"cloth"', "shader": '"meu.slang"'}
    return 'spawn("look", { ' + ", ".join(f"{k} = {v}" for k, v in {**padrao, **campos}.items()) + " }) "


class Sombreadores(Quadro):
    def grava(self, texto, nome="meu.slang"):
        (self.pasta / "palco").mkdir(exist_ok=True)
        (self.pasta / "palco" / nome).write_text(texto, encoding="utf8")

    def cor(self, pontos, x=MEIO[0], y=MEIO[1]):
        return pontos[y][x][:3]

    def erro(self, objeto):
        r = self.roda(self.jogo(PALCO.format(objeto=objeto, sol="0, 0, 1")), "--headless", "--shot", self.pasta / "e.png")
        self.assertNotEqual(r.returncode, 0)
        return r.stderr

    def test_a_cor_vem_do_jogo(self):
        self.grava(VERDE)
        numeros = {"dials": "vector.create(0.8, 0, 0)", "dialTint": "vector.create(0, 1, 0)"}
        for extra in ({}, {"opacity": 0.99}, {"model": '"box"'}):  # sólido, transparente e outro modelo
            with self.subTest(extra):
                verde = self.cor(self.palco(pano(**numeros, **extra)))
                self.assertGreater(verde[1], verde[0] + 80)

    def test_uma_normal_nula_nao_deixa_buraco_preto(self):
        # Um galho mais fino que um ponto da tela tem normais que se anulam: sem cuidado, ele saía preto.
        self.grava("void surface(inout Paint paint, Spot spot) { paint.normal = 0; }")
        cinza = self.cor(self.palco(pano(tint="vector.create(0.8, 0.8, 0.8)")))
        self.assertGreater(min(cinza), 60)

    def test_o_furo_fura_tambem_a_sombra(self):
        self.grava("void surface(inout Paint paint, Spot spot) { if (abs(spot.uv.x - 0.5) < 0.2) paint.cover = 0; }")
        # O sol vem da direita: a sombra cai 1 m à esquerda, 67 pontos, na parede 1 m atrás.
        pontos = self.palco(PAREDE + pano(), sol="1, 0, 1")
        parede = self.cor(pontos, x=400)[0]
        self.assertAlmostEqual(self.cor(pontos)[0], parede, delta=6)
        self.assertAlmostEqual(self.cor(pontos, x=MEIO[0] - 67)[0], parede, delta=12)
        self.assertLess(self.cor(pontos, x=MEIO[0] - 67 - 24)[0], parede - 60)

    def test_a_forma_muda_com_a_sombra(self):
        self.grava("void bend(inout float3 at, inout float3 normal, Spot spot) { at.y += spot.dials.x; }")
        pontos = self.palco(PAREDE + pano(tint="vector.create(1, 0, 0)", dials="vector.create(1, 0, 0)"), sol="1, 0, 1")
        self.assertGreater(self.cor(pontos, y=MEIO[1] - 67)[0], self.cor(pontos, y=MEIO[1] - 67)[1] + 60)
        parede = self.cor(pontos, x=400)[0]
        self.assertAlmostEqual(self.cor(pontos)[0], parede, delta=6)
        self.assertLess(self.cor(pontos, x=MEIO[0] - 67, y=MEIO[1] - 67)[0], parede - 60)

    def test_a_tela_inteira_e_a_distancia(self):
        self.grava("float3 screen(View view) { return view.uv.x < 0.5 ? view.dialTint : view.ahead(view.uv) / 20; }")
        jogo = self.jogo(PALCO.format(objeto=PAREDE + 'state.screenShader = "meu.slang" state.screenTint = vector.create(0, 0, 1)',
                                      sol="0, 0, 1"))
        pontos = le_png(self.foto(jogo, "--headless"))[2]
        self.assertEqual(self.cor(pontos, x=100), (0, 0, 255))
        # A face da parede está a 11 m.
        self.assertAlmostEqual(self.cor(pontos, x=400)[0], 255 * 11 / 20, delta=2)

    def test_o_transparente_sabe_o_que_ha_atras(self):
        # A parede está a 11 m da câmera e o pano a 10: sobra 1 m dentro dele; no sólido, nada muda.
        self.grava("void surface(inout Paint paint, Spot spot) { paint.color = 0; "
                   "paint.glow = float3(min(spot.behind - length(spot.at - spot.eye), 4) / 4, spot.sunFrom.z, spot.behind > 1e8); }")
        perto, longe = (self.cor(self.palco(fundo + pano(softEdge="true"))) for fundo in (PAREDE, PAREDE.replace("-1.5", "-3")))
        self.assertGreater(longe[0], perto[0] + 40)
        self.assertGreater(perto[1], 150)
        self.assertLess(perto[2], 60)
        self.assertGreater(self.cor(self.palco(pano(softEdge="true")))[2], 150)

    def test_o_macio_em_um_quarto_dos_pontos_fica_igual_e_nao_vaza(self):
        # Um pano liso, com um bloco na frente: a cor é a mesma, e a beira do bloco continua limpa.
        self.grava("void surface(inout Paint paint, Spot spot) { paint.color = 0; paint.glow = float3(0, 0.5, 0); paint.cover = 0.5; }")
        bloco = 'spawn("look", { model = "box", at = vector.create(0, 0, 2), scale = vector.create(0.3, 0.3, 0.3), tint = vector.create(1, 0, 0) }) '
        inteiro, quarto = (self.palco(PAREDE + bloco + pano(softEdge="true", coarse=c)) for c in ("false", "true"))
        for x, y in ((MEIO[0] - 25, MEIO[1]), MEIO, (MEIO[0], MEIO[1] + 25), (400, 200), (20, 20)):
            for a, b in zip(self.cor(inteiro, x, y), self.cor(quarto, x, y)):
                self.assertAlmostEqual(a, b, delta=4)

    def test_quem_nao_faz_sombra_aparece_sem_ela(self):
        self.grava("void surface(inout Paint paint, Spot spot) { paint.color = float3(0, 1, 0); }")
        com, sem = (self.palco(PAREDE + pano(shadow=s), sol="1, 0, 1") for s in ("true", "false"))
        self.assertGreater(self.cor(sem, x=MEIO[0] - 67)[0], self.cor(com, x=MEIO[0] - 67)[0] + 60)
        self.assertEqual(self.cor(sem), self.cor(com))

    def test_descartar_o_ponto_tambem_fura_a_sombra(self):
        self.grava("void surface(inout Paint paint, Spot spot) { if (abs(spot.uv.x - 0.5) < 0.2) discard; }")
        pontos = self.palco(PAREDE + pano(), sol="1, 0, 1")
        self.assertAlmostEqual(self.cor(pontos, x=MEIO[0] - 67)[0], self.cor(pontos, x=400)[0], delta=12)

    def test_o_que_dobra_para_longe_nao_some(self):
        # O pano está fora da tela, 6 m abaixo, e o shader o traz para o meio.
        dobra = "void bend(inout float3 at, inout float3 normal, Spot spot) { at.y += 6; }"
        for texto, aparece in ((dobra, False), ("static const float bendReach = 6; " + dobra, True)):
            self.grava(texto)
            cor = self.cor(self.palco(pano(at="vector.create(0, -6, 0)", tint="vector.create(1, 0, 0)")))
            self.assertEqual(cor[0] > 100, aparece)

    def test_o_erro_aponta_a_linha(self):
        self.grava(VERDE + "\n\nfloat3 screen(View view) { return nada; }")
        self.assertIn("meu.slang:3: nome desconhecido: nada", self.erro(pano()))
        self.grava('#include "fora/conta.slang"\nvoid surface(inout Paint paint, Spot spot) {}')
        (self.pasta / "palco/fora").mkdir()
        self.grava("\n\nfloat um() { return dois; }", "fora/conta.slang")
        self.assertIn("fora/conta.slang:3", self.erro(pano()))
        self.grava("void surface(float a) {}")
        self.assertIn("meu.slang: as funções precisam ser", self.erro(pano()))
        self.grava("// void surface(inout Paint paint, Spot spot) {}")
        self.assertIn("meu.slang: falta uma função", self.erro(pano()))
        self.grava(VERDE)
        self.assertIn("screen()", self.erro('state.screenShader = "meu.slang"'))

    def test_sem_o_compilador_usa_o_guardado(self):
        self.grava(VERDE)
        jogo = self.jogo(PALCO.format(objeto=pano(dials="vector.one"), sol="0, 0, 1"))
        certa = self.foto(jogo, "--headless").read_bytes()
        sozinha = self.pasta / "engine"
        sozinha.mkdir()
        shutil.copy(EXE, sozinha)
        comando = self.comando(jogo, "--headless", "--shot", self.pasta / "b.png")
        comando["args"][0] = sozinha / EXE.name
        r = subprocess.run(**comando, capture_output=True, timeout=300)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual((self.pasta / "b.png").read_bytes(), certa)
        shutil.rmtree(jogo / ".adam")
        r = subprocess.run(**comando, capture_output=True, timeout=300)
        self.assertIn("o compilador não está aqui", r.stderr)


if __name__ == "__main__":
    unittest.main()
