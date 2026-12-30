"""Desenha as folhas de sprite da prova em 2D: o robô e o besouro. Rode na raiz: python3 tests/ferramentas/folha.py

É arte da própria Adam, sob a licença do repositório. As pernas do robô seguem a mesma passada do boneco 3D.
"""
import math
from pathlib import Path

from passada import ANDAR, CORRER, curva, mistura, perna, quadril_de, suave
from robo import grava

CORES = {"o": (38, 34, 52), "c": (226, 229, 216), "d": (164, 172, 180), "b": (96, 104, 128), "e": (64, 70, 92),
         "k": (28, 48, 66), "w": (126, 240, 226), "r": (236, 92, 72), "a": (250, 188, 74), "f": (255, 244, 200),
         "v": (150, 60, 96), "m": (104, 40, 78), "p": (206, 96, 118)}
CABECA = """
......rr......
......oo......
..cccccccccc..
.ccccccccccccc
cccckkkkkkkkkk
ccckkkkwwkkwwk
dcckkkkwwkkwwk
dcckkkkkkkkkkk
ddccckkkkkkkk.
.dddccccccccc.
..dddddddddd..
""".split()
TRONCO = """
..ccccccccc..
.ccccccccccc.
dcccccaacccc.
dccccaaaaccc.
ddcccaaaaccc.
ddccccaacccc.
.ddccccccccc.
.dddddddddd..
...bbbbbbb...
""".split()


class Quadro:
    """Camadas de pontos, de trás para a frente; cada uma ganha o próprio contorno e o próprio volume."""

    def __init__(self, largura, altura):
        self.largura, self.altura = largura, altura
        self.cor = [[None] * largura for _ in range(altura)]
        self.relevo = [[0.0] * largura for _ in range(altura)]

    def camada(self, pontos, contorno=True, volume=4.0, fundo=0.0):
        pontos = {(x, y): c for (x, y), c in pontos.items() if 0 <= x < self.largura and 0 <= y < self.altura}
        if contorno:
            for x, y in list(pontos):
                for v in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
                    if v not in pontos and 0 <= v[0] < self.largura and 0 <= v[1] < self.altura:
                        pontos[v] = "o"
        for (x, y), c in pontos.items():
            # Mais alto quanto mais longe da borda: uma forma roliça.
            borda = min((math.hypot(i, j) for i in range(-5, 6) for j in range(-5, 6) if (x + i, y + j) not in pontos),
                        default=6)
            t = min(borda / 5, 1)
            self.cor[y][x] = c
            self.relevo[y][x] = fundo + volume * math.sqrt(1 - (1 - t) ** 2)


def traco(pontos, a, b, raio, cor):
    longe = max(abs(b[0] - a[0]), abs(b[1] - a[1]), 1)
    passos = int(longe * 3) + 1
    for i in range(passos + 1):
        x, y = mistura(a[0], b[0], i / passos), mistura(a[1], b[1], i / passos)
        for px in range(math.floor(x - raio - 1), math.ceil(x + raio + 2)):
            for py in range(math.floor(y - raio - 1), math.ceil(y + raio + 2)):
                if (px + 0.5 - x) ** 2 + (py + 0.5 - y) ** 2 <= raio * raio:
                    pontos[px, py] = cor


def carimbo(desenho, x, y):
    return {(x + i, y + j): c for j, linha in enumerate(desenho) for i, c in enumerate(linha) if c != "."}


# O robô: quadros de 48 pontos, com os pés 4 pontos acima da borda.
LADO, CHAO, MEIO = 48, 44, 22
PASSO = 15.0  # pontos por metro da passada: as pernas dele são curtas


def robo(quadril, pes, bracos, cabeca=0.0, deita=0.0, clarao=None):
    """quadril: altura em metros da passada. bracos: (perto, longe), cada um o giro do ombro e o do cotovelo."""
    quadro = Quadro(LADO, LADO)
    alto = CHAO - quadril * PASSO

    def lugar(z, y):
        return MEIO + z * PASSO, CHAO - y * PASSO

    def uma_perna(pe, x, cor, sola):
        coxa, canela = perna((0, quadril), pe[:2])
        joelho = (0.43 * math.sin(coxa), quadril - 0.43 * math.cos(coxa))
        fim = (joelho[0] + 0.42 * math.sin(canela), joelho[1] - 0.42 * math.cos(canela))
        pontos = {}
        a, b, c = (lugar(z, y) for z, y in ((0, quadril), joelho, fim))
        traco(pontos, (a[0] + x, a[1]), (b[0] + x, b[1]), 1.6, cor)
        traco(pontos, (b[0] + x, b[1]), (c[0] + x, c[1]), 1.6, cor)
        ponta = (c[0] + x + 4.2 * math.cos(pe[2]), c[1] - 4.2 * math.sin(pe[2]))
        traco(pontos, (c[0] + x - 0.6, c[1] - 0.8), (ponta[0], ponta[1] - 0.8), 1.9, sola)
        quadro.camada(pontos, volume=2.5)

    ombro = (MEIO + 0.5 + deita * 11, alto - 7)

    def um_braco(giros, x, cor, mao):
        a = (ombro[0] + x, ombro[1])
        b = (a[0] + 5.5 * math.sin(giros[0]), a[1] + 5.5 * math.cos(giros[0]))
        c = (b[0] + 5.0 * math.sin(giros[0] + giros[1]), b[1] + 5.0 * math.cos(giros[0] + giros[1]))
        pontos = {}
        traco(pontos, a, b, 1.6, cor)
        traco(pontos, b, c, 1.6, cor)
        traco(pontos, c, c, 2.3, mao)
        quadro.camada(pontos, volume=2.8)
        return c

    um_braco(bracos[1], 2.5, "e", "b")
    uma_perna(pes[1], 1.5, "e", "b")
    uma_perna(pes[0], -1, "b", "d")
    base = round(alto) - 8
    quadro.camada({(round(x + deita * (base + 8 - y)), y): c
                   for (x, y), c in carimbo(TRONCO, MEIO - 7, base).items()}, volume=4.5, fundo=0.5)
    topo = base - 11 + round(cabeca)
    quadro.camada(carimbo(CABECA, MEIO - 6 + round(deita * 16), topo), volume=5, fundo=0.5)
    mao = um_braco(bracos[0], -2.5, "b", "d")
    if clarao:
        pontos = {}
        traco(pontos, (mao[0] + 5, mao[1]), (mao[0] + 5, mao[1]), clarao, "a")
        traco(pontos, (mao[0] + 5, mao[1]), (mao[0] + 5, mao[1]), clarao * 0.55, "f")
        quadro.camada(pontos, contorno=False, volume=1)
    return quadro


def robo_anda(passada, quadros, sobe, atraso, deita, balanco, cotovelo):
    alto = quadril_de(passada, sobe, atraso)
    fora = []
    for i in range(quadros):
        fase = i / quadros
        lado = math.cos(2 * math.pi * fase)
        # A perna de perto está à frente na fase 0, e o braço de perto, atrás.
        fora.append(robo(alto(fase), (passada.pe(fase), passada.pe(fase + 0.5)),
                         ((-balanco * lado, cotovelo), (balanco * lado, cotovelo)),
                         cabeca=0.8 * math.sin(4 * math.pi * fase), deita=deita))
    return fora


def folha_do_robo():
    chao = 0.08
    pe = (0.06, chao, 0), (-0.1, chao, 0)
    parado = [robo(0.9, pe, ((0.05 + 0.04 * s, 0.35), (0.1, 0.35)), cabeca=c) for s, c in ((0, 0), (1, 0), (1, 1), (0, 1))]
    salto = [robo(0.92, ((-0.05, 0.1, -0.7), (-0.2, 0.12, -0.8)), ((-2.0, -0.5), (1.5, 0.7)), deita=0.05),
             robo(0.92, ((0.3, 0.45, -0.2), (-0.3, 0.22, -0.9)), ((-2.3, -0.4), (1.8, 0.6)), deita=0.08)]
    queda = [robo(0.92, ((0.22, 0.28 + 0.03 * s, -0.2), (-0.2, 0.2 - 0.03 * s, -0.5)), ((-1.7 - 0.3 * s, -0.4), (1.7 + 0.3 * s, 0.4)),
                  cabeca=-1) for s in (0, 1)]
    pouso = [robo(h, pe, ((-0.7 * k, 0.6), (-0.4 * k, 0.6)), cabeca=k * 1.5, deita=0.12 * k)
             for h, k in ((0.68, 1), (0.72, 0.8), (0.82, 0.3))]
    soco = [robo(0.88, pe, ((-0.9, 1.6), (0.5, 0.9)), deita=-0.05), robo(0.88, pe, ((-1.2, 2.0), (0.7, 0.9)), deita=-0.08),
            robo(0.84, ((0.2, chao, 0), (-0.25, chao, -0.15)), ((1.5, 0.05), (-0.6, 0.9)), deita=0.12, clarao=4.5),
            robo(0.84, ((0.2, chao, 0), (-0.25, chao, -0.15)), ((1.45, 0.1), (-0.6, 0.9)), deita=0.12, clarao=2.5),
            robo(0.88, pe, ((0.8, 0.6), (-0.2, 0.6)), deita=0.05)]
    return [parado, robo_anda(ANDAR, 8, 0.02, 0.32, 0.02, 0.6, 0.45), robo_anda(CORRER, 8, 0.04, 0.4, 0.14, 1.0, 1.4),
            salto + queda + pouso, soco]


def besouro(fase, alto=0.0):
    """Um bicho redondo de seis pernas, com 32 por 24 pontos."""
    quadro = Quadro(32, 24)
    for longe in (True, False):
        for i, x in enumerate((9, 15, 21)):
            volta = 2 * math.pi * (fase + (0.5 if (i % 2) ^ longe else 0))
            pe = (x + 3 * math.cos(volta), 20 - max(0, 2.5 * math.sin(volta)))
            pontos = {}
            traco(pontos, (x, 15), ((x + pe[0]) / 2 + 1, 16.5), 0.9, "e" if longe else "b")
            traco(pontos, ((x + pe[0]) / 2 + 1, 16.5), pe, 0.9, "e" if longe else "b")
            quadro.camada(pontos, volume=1.2)
        if not longe:
            break
        casco = {}
        for y in range(3, 17):
            for x in range(2, 27):
                if ((x + 0.5 - 14) / 11.5) ** 2 + ((y + 0.5 - 15 + alto) / 10.5) ** 2 <= 1 and y < 16 - alto:
                    casco[x, y] = "m" if y > 12 - alto else "v" if (x + y // 2) % 7 else "p"
        quadro.camada(casco, volume=6)
        rosto = {}
        traco(rosto, (24, 14 - alto), (24, 14 - alto), 4.4, "d")
        traco(rosto, (26, 13.5 - alto), (26, 13.5 - alto), 1.9, "a")
        quadro.camada(rosto, volume=3.5, fundo=1)
    return quadro


def monta(fileiras, pasta, nome):
    largura, altura = fileiras[0][0].largura, fileiras[0][0].altura
    colunas = max(map(len, fileiras))
    vazio = Quadro(largura, altura)
    cor, relevo = [], []
    for fileira in fileiras:
        quadros = fileira + [vazio] * (colunas - len(fileira))
        for y in range(altura):
            cor.append([(*CORES[c], 255) if c else (0, 0, 0, 0) for q in quadros for c in q.cor[y]])
            linha = []
            for q in quadros:
                def h(x, y, q=q):
                    return q.relevo[min(max(y, 0), altura - 1)][min(max(x, 0), largura - 1)]
                for x in range(largura):
                    nx, ny, nz = h(x - 1, y) - h(x + 1, y), h(x, y + 1) - h(x, y - 1), 2.6
                    tamanho = math.sqrt(nx * nx + ny * ny + nz * nz)
                    linha.append((*(round((n / tamanho * 0.5 + 0.5) * 255) for n in (nx, ny, nz)), 255))
            relevo.append(linha)
    grava(pasta / f"{nome}.png", cor)
    grava(pasta / f"{nome}_relevo.png", relevo)


def main():
    pasta = Path(__file__).resolve().parents[1] / "jogos/telhado"
    monta(folha_do_robo(), pasta, "robo")
    monta([[besouro(i / 6, 0.6 * (i % 3 == 1)) for i in range(6)], [besouro(0.12, a) for a in (0, 1)]], pasta, "besouro")


if __name__ == "__main__":
    main()
