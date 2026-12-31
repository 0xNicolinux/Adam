"""Sprite, malha e lâmpada dividem a mesma luz; a janela e a captura mostram a mesma imagem.

Roda sem abrir janela: o SDL cria uma que não aparece, mas passa por todo o caminho até o sistema.
Todo desenho roda com a validação do Vulkan ligada, e qualquer aviso dela reprova.
"""
import os
import re
import shutil
import subprocess
import unittest

from malhas import figura, le_png, malha
from quadro import EXE, LUZES, PALCO, TESTES, Quadro

MAR = TESTES / "jogos/mar"
BRILHO = TESTES / "jogos/brilho"


class Imagem(Quadro):
    def test_janela_e_captura_iguais(self):
        for quadro in range(3):
            with self.subTest(quadro):
                sem = self.foto(LUZES, "--headless", "--steps", quadro, nome="sem.png").read_bytes()
                self.assertEqual(sem, self.foto(LUZES, "--headless", "--steps", quadro).read_bytes())
                # Aqui os quadros anteriores também foram desenhados, e a imagem é lida da janela.
                self.assertEqual(sem, self.foto(LUZES, "--steps", quadro, nome="janela.png").read_bytes())

    def test_janela_joga_ate_fechar(self):
        # Em tempo real, sem fim marcado. O pedido de fechar chega como um sinal do sistema.
        jogo = self.pasta / "palco"
        shutil.copytree(LUZES, jogo)
        regras = (jogo / "game.luau").read_text(encoding="utf8")
        (jogo / "game.luau").write_text(regras.replace("aim(frame() + 1)", "aim(0) print(frame())"), encoding="utf8")
        with subprocess.Popen(**self.comando(jogo, "--player", self.pasta / "dados"), stderr=subprocess.PIPE) as aberto:
            linhas = []
            for linha in aberto.stderr:  # termina se ela fechar antes da hora
                linhas.append(linha)
                if linha == "20\n":
                    break
            aberto.terminate()
            resto = aberto.communicate(timeout=60)[1]
        self.assertEqual(aberto.returncode, 0, resto)
        self.assertNotIn("Vulkan:", "".join(linhas) + resto)

    def test_sprite_e_malha_recebem_a_mesma_luz(self):
        lampada = 'spawn("lamp", { at = vector.create(0.4, 0.9, 1.5), power = 2 })'
        # Cor escura: claro demais, os dois dariam branco e o teste não veria diferença.
        cor = "tint = vector.create(0.3, 0.3, 0.3), "
        sprite = self.palco(f'spawn("look", {{ {cor}scale = vector.create(2, 2, 1) }}) {lampada}', "0.3, 0.5, 1")
        # A face da frente da caixa fica exatamente onde o sprite estava.
        caixa = self.palco('spawn("look", { model = "box", at = vector.create(0, 0, -0.5), ' + cor +
                           f'scale = vector.create(2, 2, 1) }}) {lampada}', "0.3, 0.5, 1")
        pior = max(abs(a - b) for la, lb in zip(sprite, caixa) for pa, pb in zip(la, lb) for a, b in zip(pa, pb))
        self.assertLessEqual(pior, 1)
        self.assertGreater(sprite[80][250][0], sprite[200][180][0] + 15, "a lâmpada não iluminou o lado dela")

    def test_a_imagem_de_uma_malha_se_repete(self):
        (self.pasta / "palco").mkdir()
        cantos = [(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0)]
        (self.pasta / "palco/plano.glb").write_bytes(malha(cantos, [(0, 1, 2), (0, 2, 3)], [(0, 1), (2, 1), (2, 0), (0, 0)]))
        (self.pasta / "palco/cores.png").write_bytes(figura(2, 1, lambda x, y: (255 * (1 - x), 255 * x, 0, 255)))
        for objeto in ('model = "plano.glb"', 'model = "plano.glb", opacity = 0.99'):
            linha = self.palco(f'spawn("look", {{ {objeto}, image = "cores.png" }})')[135]
            self.assertEqual([linha[x][0] > linha[x][1] for x in (190, 223, 257, 290)], [True, False, True, False])

    def test_imagem_grande_fica_guardada_comprimida(self):
        # 300 não é múltiplo de 4: o último bloco passa da borda. O acabamento tem de voltar com os canais no lugar.
        palco = self.pasta / "palco"
        palco.mkdir()
        (palco / "cor.png").write_bytes(figura(300, 300, lambda x, y: (x * 255 // 299, y * 255 // 299, 90, 255)))
        (palco / "relevo.png").write_bytes(figura(300, 300, lambda x, y: (128 + (x % 40) * 2, 100 + (y % 50), 240, 255)))
        (palco / "acabamento.png").write_bytes(figura(300, 300, lambda x, y: (0, 40 + x // 3, y * 255 // 299, 255)))
        objeto = ('spawn("look", { model = "box", scale = vector.create(3, 3, 1), image = "cor.png", '
                  'relief = "relevo.png", finish = "acabamento.png", gloss = 0.9, metal = 1 })')
        nova = self.palco(objeto, "0.3, 0.5, 1")
        guardadas = sorted(p.name for p in (palco / ".adam/images").iterdir())
        self.assertEqual(guardadas, ["acabamento.png.acabamento", "cor.png.cor", "relevo.png.relevo"])
        self.assertEqual(self.palco(objeto, "0.3, 0.5, 1"), nova)
        # Cortada no meio, ou de uma imagem que mudou, ela é refeita.
        cor = palco / ".adam/images/cor.png.cor"
        inteira = cor.read_bytes()
        cor.write_bytes(inteira[:5000])
        self.assertEqual(self.palco(objeto, "0.3, 0.5, 1"), nova)
        self.assertEqual(cor.read_bytes(), inteira)
        (palco / "cor.png").write_bytes(figura(300, 300, lambda x, y: (x * 255 // 299, 20, 20, 255)))
        self.assertNotEqual(self.palco(objeto, "0.3, 0.5, 1"), nova)

    def test_solta_da_placa_o_que_ficou_para_tras(self):
        jogo = self.pasta / "galeria"
        jogo.mkdir()
        for nome, azul in (("a", 30), ("b", 200)):
            (jogo / f"{nome}.png").write_bytes(figura(1024, 1024, lambda x, y: (x % 256, y // 4, azul, 255)))
        (jogo / "game.luau").write_text("""--!strict
return {
	start = function() state.quadro = spawn("look", { image = "a.png" }) end,
	step = function()
		if frame() == 5 then state.quadro.image = "b" .. ".png" end
		if frame() == 200 then state.quadro.image = "a.png" end
	end,
}""", encoding="utf8")
        (jogo / "components.luau").write_text("return { state = { quadro = entity } }", encoding="utf8")

        # O nome montado na hora não é lido antes.
        def ocupa(quadros, *opcoes):
            saida = self.roda(jogo, "--headless", "--times", "--steps", quadros, *opcoes).stdout
            return float(re.search(r"das imagens: ([\d.]+) MB", saida)[1])
        self.assertGreater(ocupa(190), ocupa(4) + 1)
        self.assertLess(ocupa(190, "--memory", 1), ocupa(190))
        # A que saiu volta quando é preciso.
        folgada = self.foto(jogo, "--steps", 202, nome="folgada.png").read_bytes()
        self.assertEqual(self.foto(jogo, "--steps", 202, "--memory", 1, nome="apertada.png").read_bytes(), folgada)

    def test_sombra_entre_sprite_e_malha(self):
        parede = 'spawn("look", { model = "box", at = vector.create(0, 0, -1.5), scale = vector.create(9, 9, 1) })'
        # O sol vem da direita: a sombra cai 1 m à esquerda, 67 pontos, na parede 1 m atrás.
        casos = {
            "sprite": 'spawn("look", { image = "robo.png", scale = vector.create(0.75, 1, 1) })',
            "caixa": 'spawn("look", { model = "box", scale = vector.create(0.75, 1, 0.02) })',
        }
        for nome, objeto in casos.items():
            with self.subTest(nome):
                pontos = self.palco(parede + objeto, "1, 0, 1")
                sombra, claro = pontos[135][240 - 67][0], pontos[135][240 + 67][0]
                self.assertLess(sombra, claro * 0.6)
        # O canto do robô é vazado: ali a caixa faz sombra, e ele não.
        canto = [self.palco(parede + objeto, "1, 0, 1")[135 - 30][240 - 67 - 21][0] for objeto in casos.values()]
        self.assertGreater(canto[0], canto[1] * 1.5)
        # Ao contrário: uma caixa entre o sol e o sprite o escurece.
        for sol, escuro in (("1, 0, 1", True), ("-1, 0, 1", False)):
            pontos = self.palco('spawn("look", { scale = vector.create(1, 1, 1) }) spawn("look", { model = "box", '
                                'at = vector.create(1.2, 0, 1.2), scale = vector.create(0.8, 0.8, 0.1) })', sol)
            self.assertEqual(pontos[135][240][0] < 150, escuro, (sol, pontos[135][240]))

    def test_cada_passada_parece_a_referencia(self):
        # Placas diferentes não dão a mesma imagem ponto a ponto; um defeito passa longe desta folga.
        # A de raios é tirada de uma placa que os segue. Sem isso a imagem fica perto dela, dentro da folga.
        # O céu, a água e a soma dos quadros não têm etapa própria: aparecem na imagem final do mar.
        fita = ("--tape", MAR / "fita.jsonl", "--steps", 190)
        casos = {**{etapa: (LUZES, "--show", etapa) for etapa in ("shadows", "occlusion", "bounce", "surfaces", "tones")},
                 "mirrors": (TESTES / "jogos/acabamentos", "--steps", 5, "--no-rays"), "rays": (TESTES / "jogos/acabamentos", "--steps", 5), "pools": (TESTES / "jogos/piscina", "--steps", 70), "screens": (TESTES / "jogos/sombreados", "--steps", 60),
                 "mist": (TESTES / "jogos/neblina", "--steps", 20, "--no-rays"),
                 "sky": (MAR, "--steps", 0), "water": (MAR, *fita), "temporal": (MAR, *fita, "--scale", 50),
                 "bloom": (BRILHO, "--steps", 62), "veils": (TESTES / "jogos/claustro", "--steps", 40),
                 "focus": (TESTES / "jogos/maquete", "--steps", 40), "pixels": (TESTES / "jogos/gruta", "--steps", 40),
                 "clouds": (TESTES / "jogos/nuvens", "--steps", 24), "shutter": (TESTES / "jogos/pressa", "--steps", 24),
                 "overlay": (TESTES / "jogos/telas", "--steps", 20)}
        for nome, (jogo, *args) in casos.items():
            with self.subTest(nome):
                tirada = self.foto(jogo, "--headless", *args, nome=f"{nome}.png")
                largura, altura, pontos = le_png(tirada)
                _, _, referencia = le_png(TESTES / f"imagens/{nome}.png")
                erros = [max(abs(a - b) for a, b in zip(p, q))
                         for lp, lq in zip(pontos, referencia, strict=True) for p, q in zip(lp, lq, strict=True)]
                # O driver da CI, que desenha pelo processador, arredonda os contornos de outro jeito.
                media, fora = (3, 0.02) if "ADAM_SEM_PLACA" in os.environ else (1, 0.01)
                mudou = sum(erros) / len(erros) >= media or sum(e > 24 for e in erros) / len(erros) >= fora
                if not mudou:
                    continue
                onde = TESTES / "imagens" if "ADAM_ATUALIZA" in os.environ else EXE.parent / "diferentes"
                onde.mkdir(exist_ok=True)
                (onde / f"{nome}.png").write_bytes(figura(largura, altura, lambda x, y: (*pontos[y][x], 255)))
                self.assertIn("ADAM_ATUALIZA", os.environ, f"{onde / nome}.png longe de tests/imagens/{nome}.png: {sum(erros) / len(erros):.2f} de "
                                        f"diferença média, até {media}. Se era a intenção, rode scripts/check.py --atualiza")

    def test_sombra_acompanha_quem_se_move(self):
        # A caixa anda, some e a lâmpada troca de lado: a sombra na parede precisa ir junto em cada quadro.
        jogo = self.pasta / "palco"
        shutil.copytree(LUZES, jogo)
        (jogo / "components.luau").write_text(
            "return { state = { box = entity, bulb = entity } }", encoding="utf8")
        objeto = """
state.sunLight = vector.zero
spawn("look", { model = "box", at = vector.create(0, 0, -1.5), scale = vector.create(9, 9, 1), tint = vector.create(0.5, 0.5, 0.5) })
state.box = spawn("look", { model = "box", at = vector.create(-1, 0, 0), scale = vector.create(0.4, 0.4, 0.4) })
state.bulb = spawn("lamp", { at = vector.create(-1, 0, 3), power = 12, reach = 20 })"""
        regras = PALCO.format(objeto=objeto, sol="0, 0, 1").replace("step = function() end", """step = function()
local f = frame()
if f == 0 then state.box.at = vector.create(1, 0, 0) state.bulb.at = vector.create(1, 0, 3) end
if f == 1 then state.bulb.at = vector.create(3, 0, 3) end
if f == 2 then state.box:destroy() end
end""")
        (jogo / "game.luau").write_text(regras, encoding="utf8")
        r = self.roda(jogo, "--headless", "--show", "surfaces", "--steps", 3, "--shots", self.pasta / "f")
        self.assertEqual(r.returncode, 0, r.stderr)
        # Nesta escala, 1 m são 67,5 pontos e o centro é 240. Pontos da parede ao lado da caixa, que tem 27.
        onde = {"antes": 240 - 67 - 16, "depois": 240 + 67 + 16, "outro lado": 240 + 67 - 40}
        escuro = []
        for quadro in range(4):
            linha = le_png(self.pasta / f"f/{quadro:06}.png")[2][135]
            escuro.append([nome for nome, x in onde.items() if linha[x][0] < 100])
        self.assertEqual(escuro, [["antes"], ["depois"], ["outro lado"], []])

    def test_sombra_do_sol_perto_e_longe(self):
        # A mesma cena a 1 m e a 60 m do que a câmera olha: cada alcance da sombra precisa mostrá-la.
        for x in (0, 7, 16, 60):
            with self.subTest(x):
                cena = f"""state.eye = vector.create(0, 30, 0.1) state.toward = vector.zero state.span = 140
spawn("look", {{ model = "box", at = vector.create(0, -1, 0), scale = vector.create(300, 1, 300), tint = vector.create(0.5, 0.5, 0.5) }})
spawn("look", {{ model = "box", at = vector.create({x}, 6, 0), scale = vector.create(6, 1, 6) }})
state.eye = vector.create({x}, 30, 0.1) state.toward = vector.create({x}, 0, 0) state.span = 27"""
                if x > 0:  # a câmera fica no lugar, e quem se afasta é a caixa
                    cena = cena.rsplit("state.eye", 1)[0] + "state.eye = vector.create(0, 70, 0.1)"
                pontos = self.palco(cena, "1, 1, 0")
                metro = 270 / (27 if x == 0 else 140)
                # O sol vem da direita, a 45 graus: a sombra cai 6,5 m à esquerda da caixa.
                onde = 240 + (0 if x == 0 else x) * metro - 6.5 * metro
                self.assertLess(pontos[135][round(onde)][0], pontos[100][100][0] * 0.7)

    def test_cem_lampadas_iluminam_cada_uma_o_seu_lugar(self):
        cena = """state.sunLight = vector.zero
spawn("look", { model = "box", at = vector.create(0, 0, -1), scale = vector.create(20, 20, 1), tint = vector.create(0.5, 0.5, 0.5) })
for x = -9, 9, 2 do for y = -9, 9, 2 do
  spawn("lamp", { at = vector.create(x * 0.35, y * 0.2, -0.3), power = 0.05, reach = 0.33 })
end end """
        vistas = {"plana": "", "em perspectiva": "state.lens = 22.6 "}
        for nome, vista in vistas.items():
            with self.subTest(nome):
                pontos = self.palco(cena + vista)
                metro = 67.5
                for x in range(-9, 10, 2):
                    for y in range(-9, 10, 2):
                        # Em perspectiva a parede, meio metro atrás, aparece um pouco menor.
                        perto = 1 if vista == "" else 10 / 10.5
                        a, b = round(240 + x * 0.35 * metro * perto), round(135 - y * 0.2 * metro * perto)
                        self.assertGreater(pontos[b][a][0], 95, (x, y))
                self.assertLess(pontos[135][240][0], 90)

    def test_cantos_escurecem_e_a_cena_pode_desligar(self):
        chao = ('state.eye = vector.create(0, 3, 10) state.sunLight = vector.zero state.skyLight = vector.one * 0.5 '
                'state.groundLight = state.skyLight '
                'spawn("look", { model = "box", at = vector.create(0, -1, 0), scale = vector.create(9, 1, 9), tint = vector.one * 0.4 }) '
                'spawn("look", { model = "box", tint = vector.one * 0.4, scale = vector.create(1, 1, 1) }) ')
        com, sem = self.palco(chao), self.palco(chao + "state.occlusion = 0")
        # O chão logo na frente da caixa, e o chão aberto ao lado dela.
        pe = min(com[y][240][0] for y in range(150, 185))
        self.assertLess(pe, com[180][60][0] - 12)
        self.assertLessEqual(max(sem[y][240][0] for y in range(150, 185)) - min(sem[y][240][0] for y in range(150, 185)), 2)

    def test_transparentes_se_misturam_na_ordem_da_distancia(self):
        # Uma luz igual em toda parte: a cor na tela é a do objeto. O criado primeiro é o da frente.
        cena = """state.sunLight = vector.zero state.skyLight = vector.one state.groundLight = vector.one state.occlusion = 0
spawn("look", { at = vector.create(0, 0, 1), scale = vector.create(1, 1, 1), tint = vector.create(1, 0, 0), opacity = 0.5 })
spawn("look", { at = vector.create(0.5, 0, 0.5), scale = vector.create(1, 1, 1), tint = vector.create(0, 1, 0), opacity = 0.5 })
spawn("look", { at = vector.create(0, 0, 0), scale = vector.create(4, 4, 1), tint = vector.create(0, 0, 1) })
spawn("look", { at = vector.create(-1.5, 0, -1), scale = vector.create(1, 1, 1), tint = vector.create(1, 1, 1), opacity = 0.5 })"""
        pontos = self.palco(cena)
        def tela(cor):
            return tuple(round(255 * c ** (1 / 2.2)) for c in cor)
        casos = {"só o fundo; o de trás não aparece": (240 - 90, (0, 0, 1)), "vermelho": (240 - 20, (0.5, 0, 0.5)),
                 "os dois": (240 + 20, (0.5, 0.25, 0.25)), "verde": (240 + 50, (0, 0.5, 0.5))}
        for nome, (x, cor) in casos.items():
            with self.subTest(nome):
                for visto, certo in zip(pontos[135][x], tela(cor), strict=True):
                    self.assertAlmostEqual(visto, certo, delta=2)

    def test_particulas_nascem_somem_e_nao_dependem_do_passado(self):
        emissor = ('state.occlusion = 0 state.thing = spawn("emitter", { emitRate = 60, lifetime = 0.2, emitFrom = 0.1, '
                   'emitUntil = 0.3, launch = vector.zero, scatter = vector.create(2, 2, 0), sizeStart = 0.3, sizeEnd = 0.3, emitGlow = 2 })')
        fotos = self.quadros(emissor, "", 36)
        def acesos(foto):
            return sum(p[0] > 40 for linha in foto for p in linha)
        self.assertEqual(acesos(fotos[4]), 0)      # antes de emitFrom
        self.assertGreater(acesos(fotos[15]), 500)
        self.assertEqual(acesos(fotos[34]), 0)     # emitUntil e mais uma vida depois
        # Direto no quadro 15, sem ter desenhado os do começo, a imagem é a mesma.
        direto = self.foto(self.pasta / "palco", "--headless", "--show", "surfaces", "--steps", 15)
        self.assertEqual(le_png(direto)[2], fotos[15])

    def test_pixel_art_em_quadrados_inteiros(self):
        gruta = TESTES / "jogos/gruta"
        pontos = le_png(self.foto(gruta, "--headless", "--size", "960x540", "--steps", 7))[2]
        for y in range(0, 540, 3):
            self.assertEqual(pontos[y], pontos[y + 1])
            self.assertEqual(pontos[y], pontos[y + 2])
            self.assertEqual(pontos[y][0::3], pontos[y][1::3])
            self.assertEqual(pontos[y][0::3], pontos[y][2::3])
        self.assertGreater(len({p for linha in pontos for p in linha}), 500)

    def test_desfoque_so_fora_da_distancia_nitida(self):
        def borda(foco):
            cena = (f'state.bloom = 0 state.eye = vector.create(0, 0, 6) state.lens = 40 state.focusBlur = 0.05 state.focusAt = {foco} '
                    'spawn("look", { at = vector.create(1, 0, 0), scale = vector.create(2, 2, 1), glow = 1 })')
            linha = self.quadros(cena, "", 1, "--show", "tones")[0][135]
            return sum(20 < p[0] < linha[260][0] - 20 for p in linha[200:260])
        self.assertLessEqual(borda(6), 5)
        self.assertGreater(borda(2), 10)

    def test_as_regras_e_o_desenho_veem_a_mesma_agua(self):
        # Bolinhas postas pelas regras a 5 cm da superfície: as de fora aparecem, as de dentro somem.
        jogo = self.pasta / "palco"
        shutil.copytree(MAR, jogo)
        forma = (jogo / "wave.luau").read_text(encoding="utf8")
        # Água fechada e sem espuma, que cresce para fora só na aparência.
        self.assertIn("\treturn points\n", forma)
        (jogo / "wave.luau").write_text(forma.replace(
            "\treturn points\n", "\tfor i, p in points do points[i] = v(p.x, p.y, 0) end\n\treturn points\n"), encoding="utf8")
        # De frente, e na onda de trás de um mar girado.
        for giro, atras in ((0, "false"), (0.7, "true")):
            with self.subTest(giro=giro):
                self.bolinhas_na_onda(jogo, giro, atras)

    def bolinhas_na_onda(self, jogo, giro, atras):
        vermelhos = {}
        for lado in (0.05, -0.05):
            regras = """local TURN = GIRO
local function sea(x, y, z)
return vector.create(math.cos(TURN) * x + math.sin(TURN) * z, y, math.cos(TURN) * z - math.sin(TURN) * x) end
return { start = function()
state.eye, state.toward, state.lens, state.span = sea(9, 1.2, 9), sea(0, 1.2, 0), 0, 7
if ATRAS then spawn("wave", { at = sea(0, 0, 45), turn = vector.create(0, TURN, 0), clarity = 0.004, waveSize = 0.01 }) end
state.wave = spawn("wave", { waveAge = 2, waveSize = 1.2, peel = 0.2, clarity = 0.004, turn = vector.create(0, TURN, 0) })
for i = 0, 8 do for x = -2, 4, 2 do
local at, normal = waves.at(state.wave, 5 + i * 0.75, x)
if vector.dot(normal, state.eye - state.toward) > 3 then
spawn("look", { model = "sphere", at = at + normal * LADO, scale = vector.one * 0.06, tint = vector.create(1, 0, 0), glow = 9 }) end
end end end, step = function() end }""".replace("LADO", str(lado)).replace("GIRO", str(giro)).replace("ATRAS", atras)
            (jogo / "game.luau").write_text(regras, encoding="utf8")
            pontos = le_png(self.foto(jogo, "--headless", "--show", "surfaces", "--size", "960x540"))[2]
            vermelhos[lado] = sum(r > 200 and g < 90 and b < 90 for linha in pontos for r, g, b in linha)
        self.assertGreater(vermelhos[0.05], 150)
        self.assertLess(vermelhos[-0.05], vermelhos[0.05] * 0.02, vermelhos)

    def test_rastro_fica_onde_foi_deixado(self):
        # Visto de cima, no mar plano: 4 m de rastro ao longo de x, a 30 m da onda.
        jogo = self.pasta / "palco"
        shutil.copytree(MAR, jogo)
        regras = """return { start = function()
state.eye, state.toward, state.lens, state.span = vector.create(0, 20, 30.01), vector.create(0, 0, 30), 0, 5.4
state.wave = spawn("wave", { clarity = 0.004 })
if RASTRO then for x = -2, 2 do
local _, _, _, skin = waves.at(state.wave, waves.near(state.wave, vector.create(x, 0, 30)), x)
spawn("wake", { mark = vector.create(x, skin, 0), wakeTime = (x + 2) * 0.05, breadth = 0.3 }) end end
end, step = function() end }"""
        pontos = {}
        for rastro in ("true", "false"):
            (jogo / "game.luau").write_text(regras.replace("RASTRO", rastro), encoding="utf8")
            pontos[rastro] = le_png(self.foto(jogo, "--headless"))[2]
        # 50 pontos por metro, com o centro em (240, 135).
        def mudou(x, y):
            return sum(abs(a - b) for a, b in zip(pontos["true"][y][x], pontos["false"][y][x]))
        for x in range(150, 331, 20):
            self.assertGreater(mudou(x, 135), 100, x)
            self.assertLess(mudou(x, 135 - 75) + mudou(x, 135 + 75), 10, x)
        self.assertLess(mudou(240 - 160, 135) + mudou(240 + 160, 135), 10)

    def test_sprite_mostra_um_quadro_de_cada_vez(self):
        # Uma fila de quatro quadros: vermelho, verde, azul e um só com um canto cheio.
        cores = [(230, 20, 20, 255), (20, 230, 20, 255), (20, 20, 230, 255)]
        fila = figura(16, 4, lambda x, y: cores[x // 4] if x < 12 else (230, 230, 230, 255 if x < 14 else 0))
        (self.pasta / "palco").mkdir()
        (self.pasta / "palco/fila.png").write_bytes(fila)
        (self.pasta / "palco/fila.sprite.luau").write_text(
            'return { image = "fila.png", cell = 4, tall = 2, foot = 2, clips = { a = { 0, 0, count = 3, rate = 10 }, '
            'b = { 3, 0 } } }', encoding="utf8")
        fio = ('local it = spawn("look", { model = "fila.sprite.luau" }) '
               'spawn("motion", { figure = it, clip = "%s", moment = %s, loops = true })')
        for momento, canal in ((0.05, 0), (0.1, 1), (0.29, 2), (0.3, 0), (-0.05, 2)):
            r, g, b = self.palco(fio % ("a", momento))[135][240]
            self.assertEqual((r, g, b).index(max(r, g, b)), canal, momento)
        # Dois no mesmo plano: a parte vazia de um não pode cobrir o outro.
        sozinho = self.palco(fio % ("a", 0.05))[135]
        juntos = self.palco(fio % ("a", 0.05) + " " + fio.replace("local it", "it") % ("b", 0))[135]
        self.assertLess(max(abs(p - q) for x in range(250, 290) for p, q in zip(sozinho[x], juntos[x])), 12)

    def test_bordas_sem_degraus(self):
        torta = 'spawn("look", { scale = vector.create(2, 2, 1), turn = vector.create(0, 0, 0.12) })'
        meios = {}
        for nome, liga in (("suave", ""), ("pura", "state.antialias = false ")):
            linha = [p[0] for p in self.palco(liga + torta)[100]]
            meios[nome] = sum(10 < v < max(linha) - 10 for v in linha)
        self.assertEqual(meios["pura"], 0)
        self.assertGreaterEqual(meios["suave"], 2)

    def test_movimento_nao_deixa_fantasma(self):
        # 0,15 m, 10 pontos, por quadro. Atrás da caixa o fundo precisa voltar a ser preto na hora.
        cena = 'state.thing = spawn("look", { at = vector.create(-2, 0, 0), scale = vector.create(0.5, 0.5, 1) })'
        for escala in (100, 50):
            with self.subTest(escala):
                fotos = self.quadros(cena, "state.thing.at += vector.create(0.15, 0, 0)", 20, "--scale", escala)
                linha = [p[0] for p in fotos[-1][135]]
                meio = 240 + (-2 + 0.15 * 19) * 67.5
                self.assertGreater(linha[round(meio)], 150)
                self.assertLess(max(linha[:round(meio - 17 - 4)]), 12, linha)
                self.assertLess(max(linha[round(meio + 17 + 4):]), 12, linha)
                # E a borda de quem se move também não tem degrau nem borrão largo.
                self.assertLessEqual(sum(12 < v < 140 for v in linha), 8, linha)

    def test_o_que_volta_a_aparecer_ja_vem_liso(self):
        # Um cartaz vermelho passa na frente de uma ripa torta. Logo atrás dele, ela precisa estar como sempre.
        ripa = ('spawn("look", { model = "box", scale = vector.create(0.3, 9, 0.1), turn = vector.create(0, 0, 0.5), '
                'at = vector.create(0, 0, -1) }) ')
        cartaz = 'state.thing = spawn("look", { at = vector.create(-2, 0, 1), scale = vector.create(1.5, 4, 1), tint = vector.create(1, 0, 0) })'
        certa = self.quadros(ripa, "", 1)[-1]
        vista = self.quadros(ripa + cartaz, "state.thing.at += vector.create(0.1, 0, 0)", 24)[-1]
        fim = round(240 + (-2 + 0.1 * 23 - 0.75) * 67.5) - 3
        erros = [max(abs(a - b) for a, b in zip(vista[y][x], certa[y][x])) for y in range(270) for x in range(fim - 24, fim)]
        self.assertLess(sum(erros), 8000)  # sem descartar o passado, passa de 16 mil

    def test_textura_fina_nao_chia(self):
        # Um xadrez de 256 pontos em 34 da tela, andando devagar: a soma é cinza, e igual em todo quadro.
        (self.pasta / "palco").mkdir()
        (self.pasta / "palco/xadrez.png").write_bytes(
            figura(256, 256, lambda x, y: (*[255 * ((x + y) % 2)] * 3, 255)))
        cena = 'state.thing = spawn("look", { image = "xadrez.png", scale = vector.create(0.5, 0.5, 1) })'
        for liga in ("", "state.antialias = false "):
            fotos = self.quadros(liga + cena, "state.thing.at += vector.create(0.0037, 0.0021, 0)", 8)
            vistos = [foto[y][x][0] for foto in fotos for y in range(125, 146) for x in range(230, 251)]
            self.assertLessEqual(max(vistos) - min(vistos), 3)

    def acabamento(self, ajustes, passo="", quantos=1):
        """Um quadrado aceso no meio do escuro, com as cores finais. Devolve a linha do meio de cada quadro."""
        cena = f'{ajustes} state.thing = spawn("look", {{ tint = vector.create(1, 1, 1), glow = 6 }})'
        # O último --show é o que vale.
        return [foto[135] for foto in self.quadros(cena, passo, quantos, "--show", "tones")]

    def test_brilho_se_espalha_e_a_cena_escolhe_a_cor(self):
        sem = self.acabamento("state.bloom = 0")[0]
        com = self.acabamento("state.bloom = 0.3")[0]
        # O quadrado vai de 206 a 274. O brilho cai com a distância.
        self.assertLessEqual(sem[300][0], 1)
        self.assertGreater(com[285][0], com[330][0])
        self.assertGreater(com[330][0], 3)
        quente, fria = (self.acabamento(f"state.bloom = 0.3 state.warmth = {w}")[0][285] for w in (1, -1))
        self.assertGreater(quente[0], quente[2])
        self.assertLess(fria[0], fria[2])

    def test_olho_se_acostuma_aos_poucos(self):
        # A luz some no quadro 3; o que resta, um cinza escuro, clareia quadro a quadro.
        cena = ('state.adaptation = 1 state.bloom = 0 spawn("look", { at = vector.create(0, 0, -1), '
                'scale = vector.create(20, 9, 1), tint = vector.create(0.05, 0.05, 0.05) })')
        linhas = self.acabamento(cena, "if frame() == 2 then state.thing:destroy() end", 14)
        fundo = [linha[60][0] for linha in linhas]
        self.assertLessEqual(max(fundo[:3]) - min(fundo[:3]), 1, fundo)
        self.assertEqual(fundo[4:], sorted(fundo[4:]), fundo)
        self.assertGreater(fundo[13], fundo[3] + 5, fundo)

    def test_foto_guarda_a_cena_e_nao_as_telas(self):
        # A cena é vermelha até o quadro 3, quando a foto é tirada, e depois azul. Uma faixa verde é da tela.
        jogo = self.pasta / "palco"
        jogo.mkdir()
        (jogo / "foto.rml").write_text("""<rml><head><style>
#faixa { position: absolute; left: 0; top: 0; width: 50%; height: 50%; background-color: #0f0; }
img { position: absolute; left: 50%; top: 50%; width: 50%; height: 50%; }
</style></head><body><div id="faixa"/><img src="still:pulo"/></body></rml>""", encoding="utf8")
        cena = """state.occlusion = 0 spawn("panel", { document = "foto.rml" })
state.thing = spawn("look", { scale = vector.create(9, 9, 1), tint = vector.create(1, 0, 0), glow = 1 })"""
        passo = """if frame() == 2 then spawn("still", { still = "pulo" }) end
if frame() == 3 then state.thing.tint = vector.create(0, 0, 1) end"""
        for tamanho in ("480x270", "1920x1080"):
            with self.subTest(tamanho):
                fotos = self.quadros(cena, passo, 6, "--size", tamanho)
                largura, altura = map(int, tamanho.split("x"))
                def cor(quadro, x, y):
                    return max(range(3), key=lambda c: fotos[quadro][round(altura * y)][round(largura * x)][c])
                self.assertEqual([cor(2, 0.75, 0.75), cor(3, 0.75, 0.75)], [0, 0])
                # O canto de cima da foto é cena: a faixa verde não entrou nela.
                self.assertEqual([cor(5, 0.55, 0.55), cor(5, 0.95, 0.95), cor(5, 0.75, 0.25), cor(5, 0.25, 0.25)], [0, 0, 2, 1])

    def test_foto_guardada_volta_em_outra_partida(self):
        # Na primeira vez a foto ainda não existe: nada aparece e nada reclama. Na segunda, ninguém a tira.
        jogo, jogador = self.pasta / "palco", self.pasta / "quem joga"
        jogo.mkdir()
        (jogo / "foto.rml").write_text("""<rml><head><style>
img { position: absolute; left: 50%; top: 50%; width: 50%; height: 50%; }
</style></head><body><img src="kept:pulo"/></body></rml>""", encoding="utf8")
        cena = """state.occlusion = 0 spawn("panel", { document = "foto.rml" })
state.thing = spawn("look", { scale = vector.create(9, 9, 1), tint = vector.create(%s), glow = 1 })"""
        def canto(cor, passo, quantos):
            fotos = self.quadros(cena % cor, passo, quantos, "--player", jogador)
            return [max(range(3), key=lambda c: foto[200][360][c]) for foto in fotos]
        vermelho, azul, tira = "1, 0, 0", "0, 0, 1", 'if frame() == 2 then spawn("still", { still = "pulo", stillKept = true }) end'
        self.assertEqual(canto(azul, "", 3), [2, 2, 2])
        # Na mesma partida ela aparece assim que chega ao disco, com a cena já azul.
        quadros = canto(vermelho, tira + " if frame() == 4 then state.thing.tint = vector.create(0, 0, 1) end", 25)
        self.assertEqual((quadros[0], quadros[5], quadros[-1]), (0, 2, 0))
        self.assertEqual(le_png(jogador / "fotos/pulo.png")[:2], (480, 270))
        self.assertEqual(canto(azul, "", 3), [0, 0, 0])
        # O nome vira um arquivo: um que saísse da pasta é recusado.
        regras = PALCO.format(objeto="", sol="0, 0, 1").replace("step = function() end", "step = function() " + tira.replace("pulo", "../pulo") + " end")
        r = self.roda(self.jogo(regras), "--headless", "--steps", 4, "--shot", self.pasta / "x.png", "--player", jogador)
        self.assertEqual(r.returncode, 1)
        self.assertIn("uma foto guardada só tem letras", r.stderr)

    def test_lista_que_encolhe_some_sem_reclamar(self):
        # A linha que sai ainda é consultada uma vez: um giro sem número seria um erro de estilo. "" não pede texto.
        jogo = self.pasta / "palco"
        jogo.mkdir()
        (jogo / "texts").mkdir()
        (jogo / "texts/pt.luau").write_text('return { a = "um" }', encoding="utf8")
        shutil.copy(LUZES.parent / "telas/LatoLatin-Regular.ttf", jogo)
        (jogo / "lista.rml").write_text("""<rml><head><style>
@font-face { font-family: LatoLatin; src: LatoLatin-Regular.ttf; }
p { font-family: LatoLatin; position: absolute; width: 40px; height: 40px; }
</style></head><body data-model="game"><p data-for="n : note" data-style-transform="'rotate(' + n.slope + 'deg)'"
data-style-left="n.slope * 10 + 'px'">{{ n.word | text }}</p></body></rml>""", encoding="utf8")
        cena = """spawn("panel", { document = "lista.rml" })
for i = 1, 3 do spawn("note", { slope = i, word = if i == 2 then "" else "a" }) end"""
        campos = "note = { slope = 0, word = '' }"
        self.quadros(cena, 'if frame() == 2 then for _, n in each("note") do n:destroy() end end', 5, campos=campos)

    def test_mede_o_tempo_de_cada_passada(self):
        r = self.roda(LUZES, "--headless", "--times", "--steps", 3)
        self.assertEqual(r.returncode, 0, r.stderr)
        for nome in ("sombras do sol", "superfícies", "antisserrilhado", "cores", "ao todo"):
            self.assertRegex(r.stdout, rf"\d+\.\d{{3}} ms  {nome}")

    def test_cena_parada_espera_e_volta(self):
        # Quem anda continua andando nas regras: a imagem espera, uma câmera noutro lugar aparece, e na volta tudo está onde deve.
        anda = """spawn("look", {at = vector.create(-1, 0, 0)})"""
        passo = """for _, e in each("look") do e.at += vector.create(0.02, 0, 0) end
            state.sceneStill = frame() < 60 or frame() > 110 state.eye = vector.create(0, frame() > 70 and 3 or 0, 10)
            state.toward = vector.create(0, state.eye.y, 0)"""
        q = self.quadros(anda, passo, 64)
        self.assertNotEqual(q[10], q[11])  # ainda assenta
        self.assertEqual(q[50], q[58])
        self.assertNotEqual(q[58], q[62])
        longe = self.quadros(anda, passo.replace("< 60", "< 200"), 76)
        self.assertEqual(longe[60], longe[68])
        self.assertNotEqual(longe[68], longe[74])

    def test_erros_dizem_o_que_corrigir(self):
        casos = {
            'spawn("look", { model = "casa" })': "modelo desconhecido: casa",
            'spawn("look", { image = "nada.png" })': "nada.png: não consegui abrir",
            'spawn("look", { image = "../robo.png" })': "precisa estar na pasta do jogo",
            'spawn("look", { image = "game.luau" })': "game.luau: não é um PNG",
            "state.eye = state.toward": "eye e toward são o mesmo ponto",
            'spawn("wave")': "falta wave.luau",
            'for i = 1, 257 do spawn("lamp") end': "257 lâmpadas à vista; o máximo é 256",
        }
        for codigo, trecho in casos.items():
            with self.subTest(codigo):
                jogo = self.pasta / "palco"
                shutil.copytree(LUZES, jogo, dirs_exist_ok=True)
                (jogo / "game.luau").write_text(PALCO.format(objeto=codigo, sol="0, 0, 1"), encoding="utf8")
                r = self.roda(jogo, "--headless", "--shot", self.pasta / "a.png")
                self.assertEqual(r.returncode, 1)
                self.assertIn(trecho, r.stderr)


if __name__ == "__main__":
    unittest.main()
