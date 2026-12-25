"""Desenha o sprite da prova de imagem e o relevo dele. Rode na raiz: python3 tests/ferramentas/robo.py

É arte da própria Adam, sob a licença do repositório.
"""
import struct
import zlib
from pathlib import Path

DESENHO = """
...........oo...........
..........orro..........
...........oo...........
...........oo...........
......oooooooooooo......
.....occccccccccccoo....
....occcccccccccccddo...
....occoooooooooocddo...
....ccokkkkkkkkkkoddo...
...occokwwkkkkwwkoddoo..
...odcokwwkkkkwwkoddbo..
...odcokkkkkkkkkkoddbo..
...occokkkwwwwkkkoddoo..
....occoooooooooocddo...
....occcccccccccddddo...
.....ooddddddddddddo....
.......oooooooooooo.....
........obbbbbbbo.......
......oooooooooooooo....
.....occcccccccccccdo...
..oooocccaacccccccdddooo
.obccoccaaaacccrccdddcbo
.obcoocccaacccccccdddoco
.occo.occccccccccdddo.oo
.oco..oddddddddddddo.oco
.ooo...oooooooooooo..ooo
........occo..occo......
........obbo..obbo......
........occo..occo......
.......ooccoo.occoo.....
......occcddo.occddo....
......oooooooooooooo....
"""
CORES = {".": (0, 0, 0, 0), "o": (38, 34, 52, 255), "c": (222, 226, 214, 255), "d": (160, 170, 176, 255),
         "b": (92, 100, 122, 255), "k": (28, 48, 66, 255), "w": (126, 240, 226, 255), "r": (236, 92, 72, 255),
         "a": (250, 188, 74, 255)}
# Altura de cada cor, para o relevo: contorno e visor ficam fundos.
ALTURA = {".": 0, "o": 1, "k": 1.5, "w": 1.8, "b": 2, "d": 2.4, "c": 3, "a": 3.4, "r": 3.4}


def grava(caminho, linhas):
    altura, largura = len(linhas), len(linhas[0])
    dados = b"".join(b"\0" + b"".join(bytes(p) for p in linha) for linha in linhas)

    def parte(tipo, corpo):
        return struct.pack(">I", len(corpo)) + tipo + corpo + struct.pack(">I", zlib.crc32(tipo + corpo))

    cabeca = struct.pack(">IIBBBBB", largura, altura, 8, 6, 0, 0, 0)
    caminho.write_bytes(b"\x89PNG\r\n\x1a\n" + parte(b"IHDR", cabeca) + parte(b"IDAT", zlib.compress(dados, 9)) +
                        parte(b"IEND", b""))


def main():
    pasta = Path(__file__).resolve().parents[1] / "jogos/luzes"
    linhas = DESENHO.split()
    assert len(linhas) == 32 and all(len(linha) == 24 for linha in linhas), [len(linha) for linha in linhas]
    grava(pasta / "robo.png", [[CORES[c] for c in linha] for linha in linhas])

    def h(x, y):
        # Média com os vizinhos: uma borda arredondada, não um degrau.
        pontos = [ALTURA[linhas[j][i]] for j in range(y - 1, y + 2) for i in range(x - 1, x + 2)
                  if 0 <= i < 24 and 0 <= j < 32]
        return sum(pontos) / 9

    relevo = []
    for y in range(32):
        linha = []
        for x in range(24):
            nx, ny, nz = h(x - 1, y) - h(x + 1, y), h(x, y + 1) - h(x, y - 1), 2.2
            tamanho = (nx * nx + ny * ny + nz * nz) ** 0.5
            linha.append((*(round((n / tamanho * 0.5 + 0.5) * 255) for n in (nx, ny, nz)), 255))
        relevo.append(linha)
    grava(pasta / "robo_relevo.png", relevo)


if __name__ == "__main__":
    main()
