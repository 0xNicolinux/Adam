"""Sprite, malha e lâmpada dividem a mesma luz; a janela e a captura mostram a mesma imagem.

Roda sem abrir janela: o SDL cria uma que não aparece, mas passa por todo o caminho até o sistema.
Todo desenho roda com a validação do Vulkan ligada, e qualquer aviso dela reprova.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

EXE = Path(sys.argv.pop(1)).resolve()
TESTES = Path(__file__).resolve().parent
LUZES = TESTES / "jogos/luzes"
MAR = TESTES / "jogos/mar"
TAMANHO = "480x270"

COMPONENTES = "return { state = { score = 0 } }"
# Uma parede branca de frente para a câmera, sem perspectiva. {objeto} fica diante dela.
PALCO = """return {{ start = function()
state.eye = vector.create(0, 0, 10) state.lens = 0 state.span = 4
state.sunFrom = vector.create({sol}) state.sunLight = vector.create(1, 1, 1)
state.skyLight = vector.create(0.1, 0.1, 0.1) state.groundLight = state.skyLight
state.backdrop = vector.zero
{objeto}
end, step = function() end }}"""


def le_png(caminho):
    """Largura, altura e linhas de (r, g, b), para os PNGs que a Adam grava."""
    dados = caminho.read_bytes()
    largura, altura, bits, tipo = struct.unpack(">IIBB", dados[16:26])
    canais = 4
    assert (bits, tipo) == (8, 6)
    corpo, i = b"", 8
    while i < len(dados):
        tamanho, nome = struct.unpack(">I4s", dados[i:i + 8])
        if nome == b"IDAT":
            corpo += dados[i + 8:i + 8 + tamanho]
        i += tamanho + 12
    cru, passo = zlib.decompress(corpo), largura * canais
    linhas, antes = [], bytearray(passo)
    for y in range(altura):
        filtro, linha = cru[y * (passo + 1)], bytearray(cru[y * (passo + 1) + 1:(y + 1) * (passo + 1)])
        for x in range(passo):
            a = linha[x - canais] if x >= canais else 0
            b, c = antes[x], antes[x - canais] if x >= canais else 0
            if filtro == 1:
                linha[x] = (linha[x] + a) & 255
            elif filtro == 2:
                linha[x] = (linha[x] + b) & 255
            elif filtro == 3:
                linha[x] = (linha[x] + (a + b) // 2) & 255
            elif filtro == 4:
                p = a + b - c
                perto = min((a, b, c), key=lambda v: abs(p - v))
                linha[x] = (linha[x] + perto) & 255
        linhas.append([tuple(linha[x:x + 3]) for x in range(0, passo, canais)])
        antes = linha
    return largura, altura, linhas


class Imagem(unittest.TestCase):
    def setUp(self):
        pasta = tempfile.TemporaryDirectory(dir=EXE.parent)
        self.addCleanup(pasta.cleanup)
        self.pasta = Path(pasta.name)

    def comando(self, jogo, *args):
        # Os drivers deixam memória para o sistema recolher; o nosso código é conferido nos outros testes.
        ambiente = {**os.environ, "SDL_VIDEO_DRIVER": "offscreen", "ASAN_OPTIONS": "detect_leaks=0"}
        return {"args": [EXE, jogo, "--validate", "--size", TAMANHO, *map(str, args)], "env": ambiente,
                "text": True, "encoding": "utf8"}

    def roda(self, jogo, *args):
        r = subprocess.run(**self.comando(jogo, *args), capture_output=True, timeout=300)
        self.assertNotIn("Vulkan:", r.stderr)
        return r

    def foto(self, jogo, *args, nome="a.png"):
        r = self.roda(jogo, "--shot", self.pasta / nome, *args)
        self.assertEqual(r.returncode, 0, r.stderr)
        return self.pasta / nome

    def palco(self, objeto, sol="0, 0, 1"):
        """Os pontos de uma cena simples, sem a curva de cor."""
        jogo = self.pasta / "palco"
        shutil.copytree(LUZES, jogo, dirs_exist_ok=True)
        (jogo / "components.luau").write_text(COMPONENTES, encoding="utf8")
        (jogo / "game.luau").write_text(PALCO.format(objeto=objeto, sol=sol), encoding="utf8")
        return le_png(self.foto(jogo, "--headless", "--show", "surfaces"))[2]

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
        with subprocess.Popen(**self.comando(jogo), stderr=subprocess.PIPE) as aberto:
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
        # O céu, a água e a soma dos quadros não têm etapa própria: aparecem na imagem final do mar.
        fita = ("--tape", MAR / "fita.jsonl", "--steps", 190)
        casos = {**{etapa: (LUZES, "--show", etapa) for etapa in ("shadows", "surfaces", "tones")},
                 "sky": (MAR, "--steps", 0), "water": (MAR, *fita), "temporal": (MAR, *fita, "--scale", 50)}
        for nome, (jogo, *args) in casos.items():
            with self.subTest(nome):
                tirada = self.foto(jogo, "--headless", *args, nome=f"{nome}.png")
                _, _, pontos = le_png(tirada)
                _, _, referencia = le_png(TESTES / f"imagens/{nome}.png")
                erros = [max(abs(a - b) for a, b in zip(p, q))
                         for lp, lq in zip(pontos, referencia, strict=True) for p, q in zip(lp, lq, strict=True)]
                self.assertLess(sum(erros) / len(erros), 1)
                self.assertLess(sum(e > 24 for e in erros) / len(erros), 0.01)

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

    def test_as_regras_e_o_desenho_veem_a_mesma_agua(self):
        # Bolinhas postas pelas regras a 5 cm da superfície: as de fora aparecem, as de dentro somem.
        jogo = self.pasta / "palco"
        shutil.copytree(MAR, jogo)
        forma = (jogo / "wave.luau").read_text(encoding="utf8")
        # Água fechada e sem espuma, que cresce para fora só na aparência.
        self.assertIn("\treturn points\n", forma)
        (jogo / "wave.luau").write_text(forma.replace(
            "\treturn points\n", "\tfor i, p in points do points[i] = v(p.x, p.y, 0) end\n\treturn points\n"), encoding="utf8")
        vermelhos = {}
        for lado in (0.05, -0.05):
            regras = """return { start = function()
state.eye, state.toward, state.lens, state.span = vector.create(9, 1.2, 9), vector.create(0, 1.2, 0), 0, 7
state.wave = spawn("wave", { waveAge = 2, peel = 0.2, clarity = 0.004 })
for i = 0, 8 do for x = -2, 4, 2 do
local at, normal = waves.at(state.wave, 5 + i * 0.75, x)
if vector.dot(normal, state.eye - state.toward) > 3 then
spawn("look", { model = "sphere", at = at + normal * LADO, scale = vector.one * 0.06, tint = vector.create(1, 0, 0), glow = 9 }) end
end end end, step = function() end }""".replace("LADO", str(lado))
            (jogo / "game.luau").write_text(regras, encoding="utf8")
            pontos = le_png(self.foto(jogo, "--headless", "--show", "surfaces", "--size", "960x540"))[2]
            vermelhos[lado] = sum(r > 200 and g < 90 and b < 90 for linha in pontos for r, g, b in linha)
        self.assertGreater(vermelhos[0.05], 200)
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

    def quadros(self, objeto, passo, quantos, *args):
        """O palco em movimento: passo roda a cada quadro. Devolve os pontos de cada imagem."""
        jogo = self.pasta / "palco"
        shutil.copytree(LUZES, jogo, dirs_exist_ok=True)
        (jogo / "components.luau").write_text("return { state = { thing = entity } }", encoding="utf8")
        regras = PALCO.format(objeto=objeto, sol="0, 0, 1").replace("step = function() end", f"step = function() {passo} end")
        (jogo / "game.luau").write_text(regras, encoding="utf8")
        pasta = self.pasta / "f"
        shutil.rmtree(pasta, ignore_errors=True)
        r = self.roda(jogo, "--headless", "--show", "surfaces", "--steps", quantos - 1, "--shots", pasta, *args)
        self.assertEqual(r.returncode, 0, r.stderr)
        return [le_png(pasta / f"{i:06}.png")[2] for i in range(quantos)]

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

    def test_textura_fina_nao_chia(self):
        # Um xadrez de 256 pontos em 34 da tela, andando devagar: a soma é cinza, e igual em todo quadro.
        largura = 256
        cru = b"".join(b"\0" + b"".join(bytes([255 * ((x + y) % 2)] * 3 + [255]) for x in range(largura))
                       for y in range(largura))
        def bloco(nome, dados):
            return struct.pack(">I", len(dados)) + nome + dados + struct.pack(">I", zlib.crc32(nome + dados))
        (self.pasta / "palco").mkdir()
        (self.pasta / "palco/xadrez.png").write_bytes(
            b"\x89PNG\r\n\x1a\n" + bloco(b"IHDR", struct.pack(">IIBBBBB", largura, largura, 8, 6, 0, 0, 0)) +
            bloco(b"IDAT", zlib.compress(cru)) + bloco(b"IEND", b""))
        cena = 'state.thing = spawn("look", { image = "xadrez.png", scale = vector.create(0.5, 0.5, 1) })'
        for liga in ("", "state.antialias = false "):
            fotos = self.quadros(liga + cena, "state.thing.at += vector.create(0.0037, 0.0021, 0)", 8)
            vistos = [foto[y][x][0] for foto in fotos for y in range(125, 146) for x in range(230, 251)]
            self.assertLessEqual(max(vistos) - min(vistos), 3)

    def test_erros_dizem_o_que_corrigir(self):
        casos = {
            'spawn("look", { model = "casa" })': "modelo desconhecido: casa",
            'spawn("look", { image = "nada.png" })': "nada.png: não consegui abrir",
            'spawn("look", { image = "../robo.png" })': "precisa estar na pasta do jogo",
            'spawn("look", { image = "game.luau" })': "game.luau: não é um PNG",
            "state.eye = state.toward": "eye e toward são o mesmo ponto",
            'spawn("wave")': "falta wave.luau",
            'for i = 1, 9 do spawn("lamp") end': "9 lâmpadas; por enquanto o máximo é 8",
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
