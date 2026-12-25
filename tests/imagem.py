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
            linhas = [linha for linha in iter(aberto.stderr.readline, "20\n") if linha]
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
        for etapa in ("shadows", "surfaces", "tones"):
            with self.subTest(etapa):
                tirada = self.foto(LUZES, "--headless", "--show", etapa, nome=f"{etapa}.png")
                _, _, pontos = le_png(tirada)
                _, _, referencia = le_png(TESTES / f"imagens/{etapa}.png")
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

    def test_erros_dizem_o_que_corrigir(self):
        casos = {
            'spawn("look", { model = "casa" })': "modelo desconhecido: casa",
            'spawn("look", { image = "nada.png" })': "nada.png: não consegui abrir",
            'spawn("look", { image = "../robo.png" })': "precisa estar na pasta do jogo",
            'spawn("look", { image = "game.luau" })': "game.luau: não é um PNG",
            "state.eye = state.toward": "eye e toward são o mesmo ponto",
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
