"""Desenha as imagens das duas fases de prova: os blocos de degraus, e o relevo e o chão de vale. Rode na raiz: python3 tests/ferramentas/fases.py

É arte da própria Adam, sob a licença do repositório.
"""
import math
import shutil
import struct
import zlib
from pathlib import Path

from robo import grava

LADO = 32
COLUNAS, LINHAS = 8, 4


def acaso(x, y, semente=0):
    """Um número de 0 a 1 que só depende do lugar."""
    n = (x * 374761393 + y * 668265263 + semente * 1274126177) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 0xFFFF


def nuvem(x, y, passo, semente, lado=LADO):
    """Ruído suave que se repete a cada lado."""
    vezes = lado // passo
    i, j, u, v = x // passo, y // passo, (x % passo) / passo, (y % passo) / passo
    u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
    i, j = int(i), int(j)
    canto = [[acaso((i + a) % vezes, (j + b) % vezes, semente) for a in (0, 1)] for b in (0, 1)]
    return sum(canto[b][a] * (u if a else 1 - u) * (v if b else 1 - v) for a in (0, 1) for b in (0, 1))


def entre(a, b, t):
    t = min(max(t, 0), 1)
    return tuple(p + (q - p) * t for p, q in zip(a, b))


# Cada desenho devolve a cor e a altura de um ponto, para a imagem e para o relevo.
def pedra(x, y, soma=15):
    # Pedras redondas: a distância até o miolo da mais perto, repetindo nas bordas.
    pontos = [((i + 0.2 + 0.6 * acaso(i, j, 7)) * 11 - 0.5, (j + 0.2 + 0.6 * acaso(i, j, 8)) * 11 - 0.5, i * 3 + j)
              for i in range(3) for j in range(3)]
    perto = sorted((min(abs(x - px), 33 - abs(x - px)) ** 2 + min(abs(y - py), 33 - abs(y - py)) ** 2, n)
                   for px, py, n in pontos)
    fresta = math.sqrt(perto[1][0]) - math.sqrt(perto[0][0])
    tom = acaso(perto[0][1], 3, 9)
    cor = entre((74, 62, 58), entre((118, 98, 82), (134, 118, 104), tom), fresta / 3)
    cor = entre(cor, (92, 78, 70), nuvem(x, y, 8, 1) * 0.5)
    alto = min(fresta / 4, 1) * 2
    # De um lado sem vizinho, a borda se arredonda e, em cima, cresce a grama.
    for falta, longe in ((not soma & 2, LADO - 1 - x), (not soma & 4, LADO - 1 - y), (not soma & 8, x)):
        if falta and longe < 4:
            cor, alto = entre((52, 42, 44), cor, longe / 4), alto * longe / 4
    if not soma & 1:
        fio = 7 + 4 * acaso(x // 2, 0, 4) + 2 * math.sin(x * math.tau / LADO * 2)
        if y < fio:
            cor = entre((150, 188, 62), (52, 108, 44), y / fio + 0.35 * (acaso(x, y, 5) - 0.5))
            alto = 3 - y / fio
        elif y < fio + 3:
            cor = entre((44, 40, 36), cor, (y - fio) / 3)
    return (*cor, 255), alto


def tabua(x, y):
    if y >= 9:
        apoio = 3 <= x % LADO < 7 and y < 15
        return ((84, 54, 34, 255), 1) if apoio else ((0, 0, 0, 0), 0)
    veio = nuvem(x, y * 3 % LADO, 8, 11)
    cor = entre((168, 116, 66), (122, 78, 44), veio)
    beira = y in (0, 8) or x % 16 == 0
    return (*entre(cor, (72, 44, 28), 0.7 if beira else 0), 255), 0.5 if beira else 2 + veio


def flor(x, y):
    dx, dy = x - 16, y - 11
    longe, volta = math.hypot(dx, dy), math.atan2(dy, dx)
    if longe < 3:
        return (250, 206, 84, 255), 3
    if longe < 6.5 + 2 * math.cos(5 * volta):
        return (*entre((255, 244, 240), (226, 110, 132), longe / 9), 255), 2
    if y > 14 and abs(x - 16 - 1.5 * math.sin(y / 5)) < 1.3:
        return (70, 128, 52, 255), 1
    if y > 18 and abs(abs(x - 16) - (y - 18) * 0.55) < 2.2 and y < 30:
        return (92, 156, 60, 255), 1
    return (92, 156, 60, 0), 0


def muro(x, y):
    fileira = y // 8
    ao_lado = (x + 8 * (fileira % 2)) % 16
    junta = y % 8 == 0 or ao_lado == 0
    tom = acaso((x + 8 * (fileira % 2)) // 16 % 2, fileira, 21)
    cor = entre((58, 62, 78), (74, 76, 92), tom)
    return (*entre(cor, (38, 40, 54), 0.8 if junta else nuvem(x, y, 8, 22) * 0.3), 255), 0 if junta else 2


def topo(x, y):
    cor = entre((132, 172, 58), (64, 122, 46), nuvem(x, y, 8, 31) * 0.7 + 0.5 * acaso(x, y, 32))
    return (*cor, 255), 2 + 1.5 * acaso(x, y, 32)


def grava_alturas(caminho, linhas):
    """Cinza de 16 bits, de alturas entre 0 e 1."""
    cru = b"".join(b"\0" + struct.pack(f">{len(linha)}H", *(round(65535 * min(max(h, 0), 1)) for h in linha))
                   for linha in linhas)

    def parte(tipo, corpo):
        return struct.pack(">I", len(corpo)) + tipo + corpo + struct.pack(">I", zlib.crc32(tipo + corpo))

    caminho.write_bytes(b"\x89PNG\r\n\x1a\n" + parte(b"IHDR", struct.pack(">IIBBBBB", len(linhas[0]), len(linhas),
                        16, 0, 0, 0, 0)) + parte(b"IDAT", zlib.compress(cru, 9)) + parte(b"IEND", b""))


# O vale: 512 m por 128 m, um ponto por metro.
LARGO, FUNDO, ALTO = 512, 128, 36


def trilha(x):
    """O z do meio do caminho."""
    return 64 + 17 * math.sin(x / 47) + 7 * math.sin(x / 19 + 1)


def altura(x, z):
    """Em metros."""
    longe = abs(z - trilha(x))
    monte = sum(nuvem(x, z, passo, 40 + passo, 512) * passo * 0.2 for passo in (4, 8, 16, 32, 64))
    encosta = max(longe - 7, 0)
    parede = 26 * (1 - math.exp(-(encosta / 26) ** 2))
    caminho = 3 + 2.5 * math.sin(x / 61) + 0.12 * nuvem(x, z, 4, 3, 512)
    return caminho + parede * (0.55 + monte / 26) + min(encosta / 12, 1) * monte * 0.35


def vale(pasta):
    pasta.mkdir(exist_ok=True)
    grava_alturas(pasta / "relevo.png", [[altura(x, z) / ALTO for x in range(LARGO + 1)] for z in range(FUNDO + 1)])
    grava(pasta / "pintura.png", [[(round(255 * min(max((3.2 - abs(z - trilha(x)) + 1.6 * nuvem(x, z, 4, 77, 512)) / 1.6,
                                                        0), 1)), 0, 0, 255) for x in range(LARGO)] for z in range(FUNDO)])
    lado = 128

    def ruido(x, y, semente, passos):
        return sum(nuvem(x, y, p, semente + p, lado) * p for p in passos) / sum(passos)

    def grama(x, y):
        fio = ruido(x * 3 % lado, y, 5, (2, 4))
        cor = entre((58, 86, 30), (122, 140, 58), fio * 0.8 + 0.5 * ruido(x, y, 9, (16, 32)) - 0.2)
        return cor, fio * 3

    def rocha(x, y):
        camada = ruido(x, (y * 2 + 6 * math.sin(x * math.tau / lado)) % lado, 3, (4, 8, 16))
        racha = abs(ruido(x, y, 61, (8, 16, 32)) - 0.5) * 12
        return entre((62, 58, 56), entre((112, 102, 92), (150, 140, 126), camada), racha), camada * 5 + min(racha, 1) * 3

    def terra(x, y):
        grao = ruido(x, y, 21, (2, 4, 8))
        pedrinha = nuvem(x, y, 8, 33, lado) > 0.8
        return ((146, 130, 110) if pedrinha else entre((92, 68, 46), (142, 110, 76), grao)), grao * 2 + 3 * pedrinha

    for nome, desenho in (("grama", grama), ("rocha", rocha), ("terra", terra)):
        pontos = [[desenho(x, y) for x in range(lado)] for y in range(lado)]
        grava(pasta / f"{nome}.png", [[(*map(round, cor), 255) for cor, _ in linha] for linha in pontos])
        relevo = []
        for y in range(lado):
            linha = []
            for x in range(lado):
                dx = pontos[y][(x + 1) % lado][1] - pontos[y][x - 1][1]
                dy = pontos[(y + 1) % lado][x][1] - pontos[y - 1][x][1]
                tamanho = math.hypot(dx * 0.4, dy * 0.4, 1)
                linha.append((*(round(127.5 + 127.5 * c / tamanho) for c in (-dx * 0.4, dy * 0.4, 1)), 255))
            relevo.append(linha)
        grava(pasta / f"{nome}_relevo.png", relevo)


def main():
    jogos = Path(__file__).resolve().parents[1] / "jogos"
    degraus(jogos / "degraus")
    vale(jogos / "vale")
    for nome in ("blocos.png", "blocos_relevo.png"):  # a ruína do vale usa os mesmos blocos
        shutil.copyfile(jogos / "degraus" / nome, jogos / "vale" / nome)


def degraus(pasta):
    outros = {(4, 0): tabua, (5, 0): flor, (6, 0): muro, (7, 0): topo,
              (4, 1): lambda x, y: pedra(x, y, 14), (5, 1): lambda x, y: tabua(x, y % 9)}
    cores = [[(0, 0, 0, 0)] * (COLUNAS * LADO) for _ in range(LINHAS * LADO)]
    relevo = [[(128, 128, 255, 255)] * (COLUNAS * LADO) for _ in range(LINHAS * LADO)]
    for linha in range(LINHAS):
        for coluna in range(COLUNAS):
            soma = linha * 4 + coluna
            desenho = (lambda x, y, s=soma: pedra(x, y, s)) if coluna < 4 else outros.get((coluna, linha))
            if desenho is None:
                continue
            pontos = [[desenho(x, y) for x in range(LADO)] for y in range(LADO)]
            for y in range(LADO):
                for x in range(LADO):
                    cores[linha * LADO + y][coluna * LADO + x] = tuple(round(c) for c in pontos[y][x][0])
                    dx = pontos[y][min(x + 1, 31)][1] - pontos[y][max(x - 1, 0)][1]
                    dy = pontos[min(y + 1, 31)][x][1] - pontos[max(y - 1, 0)][x][1]
                    n = [-dx * 0.35, dy * 0.35, 1]
                    tamanho = math.hypot(*n)
                    relevo[linha * LADO + y][coluna * LADO + x] = (*(round(127.5 + 127.5 * c / tamanho) for c in n), 255)
    grava(pasta / "blocos.png", cores)
    grava(pasta / "blocos_relevo.png", relevo)


if __name__ == "__main__":
    main()
