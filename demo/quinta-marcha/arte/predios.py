"""Desenha os prédios da Avenida Neon, pixel a pixel, sem dependências.

    python3 arte/predios.py [pasta de saída]     # padrão: assets/

Cada arquivo traz o prédio inteiro e três reduções à metade, lado a lado, como as outras
imagens de beira de estrada.
"""
import random
import struct
import sys
import zlib
from pathlib import Path

INK, WALL, LIGHTER, SIDE, EDGE = (12, 7, 32), (58, 27, 92), (84, 38, 118), (32, 16, 62), (128, 58, 150)
DARK, DIM = (24, 18, 66), (52, 40, 108)
AMBER, CREAM, PINK, CYAN, RED = (255, 164, 84), (255, 214, 140), (255, 84, 148), (110, 232, 240), (255, 70, 80)


class Sheet:
    def __init__(self, w, h):
        self.w, self.h, self.px = w, h, [[(0, 0, 0, 0)] * w for _ in range(h)]

    def box(self, x, y, w, h, color):
        for j in range(max(0, y), min(self.h, y + h)):
            for i in range(max(0, x), min(self.w, x + w)):
                self.px[j][i] = (*color, 255)

    def glow(self, x, y, w, h, color, reach=5):
        """Halo em xadrez em volta de um letreiro, só sobre a parede."""
        for j in range(max(0, y - reach), min(self.h, y + h + reach)):
            for i in range(max(0, x - reach), min(self.w, x + w + reach)):
                d = max(x - i, i - x - w + 1, y - j, j - y - h + 1)
                if d > 0 and self.px[j][i][3] and (d < 3 or (i + j) % 2 == 0):
                    k = .45 * (1 - d / (reach + 1))
                    self.px[j][i] = (*(round(a + (b - a) * k) for a, b in zip(self.px[j][i], color)), 255)

    def half(self):
        out = Sheet(self.w // 2, self.h // 2)
        for y in range(out.h):
            for x in range(out.w):
                four = [self.px[2 * y + j][2 * x + i] for j in (0, 1) for i in (0, 1)]
                solid = [p for p in four if p[3]]
                if len(solid) >= 2:
                    out.px[y][x] = (*(round(sum(p[c] for p in solid) / len(solid)) for c in range(3)), 255)
        return out

    def save(self, path):
        levels = [self]
        for _ in range(3):
            levels.append(levels[-1].half())
        rows = []
        for y in range(self.h):
            row = [p for n in levels for p in (n.px[y] if y < n.h else [(0, 0, 0, 0)] * n.w)]
            rows.append(b"\0" + b"".join(bytes(p) for p in row))
        chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
        header = struct.pack(">IIBBBBB", sum(n.w for n in levels), self.h, 8, 6, 0, 0, 0)
        path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                         + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))


def tower(s, dice, x, y, w, side, pane, gap, tone=AMBER, bottom=34, lit=.42):
    """Bloco com face lateral à esquerda; janelas em grade, acesas por apartamento."""
    h = s.h - y
    s.box(x, y, w, h, INK)
    s.box(x + 1, y + 1, side, h - 1, SIDE)
    s.box(x + side + 1, y + 1, w - side - 2, h - 1, WALL)
    s.box(x + side + 1, y + 1, 1, h - 1, EDGE)
    s.box(x - 2, y - 3, w + 4, 5, INK), s.box(x - 1, y - 2, w + 2, 2, LIGHTER), s.box(x + side, y - 2, w - side + 1, 1, EDGE)
    pw, ph = pane
    for face, start, width, step in ((0, x + 4, side - 5, pw - 1), (1, x + side + 5, w - side - 9, pw)):
        cols = max(1, (width + gap) // (step + gap))
        left = start + (width - cols * (step + gap) + gap) // 2
        for row in range((h - bottom - 10) // (ph + 5)):
            top = y + 9 + row * (ph + 5)
            if face:
                s.box(x + side + 2, top + ph + 1, w - side - 3, 1, LIGHTER)
            col = 0
            while col < cols:
                run = dice.choice((1, 1, 2, 3))  # um apartamento ocupa janelas vizinhas
                on = dice.random() < lit * (1 if face else .7)
                color = dice.choices((tone, CREAM, PINK, CYAN), (6, 3, 1, .7))[0]
                for c in range(col, min(cols, col + run)):
                    wx = left + c * (step + gap)
                    s.box(wx, top, step, ph, color if on else DARK)
                    if on:
                        s.box(wx, top + ph - 2, step, 2, tuple(int(v * .72) for v in color))
                        if dice.random() < .25:  # cortina pela metade
                            s.box(wx, top, step, ph // 2, tuple(int(v * .6) for v in color))
                    else:
                        s.box(wx, top, step, 1, DIM)
                col += run
    return h


def shop(s, dice, x, w, color, height=28):
    top = s.h - height
    s.box(x, top, w, height, INK)
    s.box(x, top, w, 2, color)
    for i in range(0, w - 2, 6):  # toldo listrado
        s.box(x + 1 + i, top + 3, 3, 5, color), s.box(x + 4 + i, top + 3, 3, 5, (240, 226, 240))
    s.box(x + 4, top + 11, w - 24, height - 14, CREAM), s.box(x + 4, top + height - 9, w - 24, 6, AMBER)
    for i in range(x + 10, x + w - 24, 12):
        s.box(i, top + 11, 1, height - 14, INK)
        s.box(i - 7, s.h - 12, 4, 9, (92, 40, 76))
    s.box(x + w - 16, top + 11, 11, height - 11, (150, 84, 96)), s.box(x + w - 14, top + 13, 7, 8, CREAM)
    s.glow(x, top, w, 8, color, 7)


def sign(s, x, y, w, h, color, letters):
    """Letreiro vertical: moldura acesa e sinais em blocos."""
    s.box(x, y, w, h, INK), s.box(x + 1, y + 1, w - 2, h - 2, color), s.box(x + 2, y + 2, w - 4, h - 4, INK)
    step = (h - 6) // len(letters)
    for n, glyph in enumerate(letters):
        for row, line in enumerate(glyph):
            for col, dot in enumerate(line):
                if dot == "#":
                    s.box(x + w // 2 - 3 + col * 2, y + 4 + n * step + row * 2, 2, 2, (255, 240, 250))
    s.glow(x, y, w, h, color)


def antenna(s, x, y, h):
    s.box(x, y - h, 1, h, EDGE), s.box(x - 3, y - h + 6, 7, 1, EDGE), s.box(x - 1, y - h - 2, 3, 3, RED)


def tank(s, x, y):
    s.box(x + 2, y - 6, 2, 6, INK), s.box(x + 14, y - 6, 2, 6, INK)
    s.box(x, y - 20, 18, 15, INK), s.box(x + 1, y - 19, 16, 13, LIGHTER), s.box(x + 1, y - 19, 5, 13, SIDE)
    s.box(x + 1, y - 14, 16, 1, INK), s.box(x + 4, y - 23, 10, 3, INK)


H, O, T, E, L = ("# #", "# #", "###", "# #", "# #"), ("###", "# #", "# #", "# #", "###"), ("###", " # ", " # ", " # ", " # "), ("###", "#  ", "###", "#  ", "###"), ("#  ", "#  ", "#  ", "#  ", "###")
B, A, R = ("## ", "# #", "## ", "# #", "## "), (" # ", "# #", "###", "# #", "# #"), ("## ", "# #", "## ", "# #", "# #")


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / "assets"
    dice = random.Random(12)
    # hotel de dois corpos
    s = Sheet(144, 256)
    tower(s, dice, 44, 26, 96, 22, (6, 9), 4), tower(s, dice, 4, 92, 60, 14, (6, 8), 4, lit=.5)
    antenna(s, 118, 24, 22), tank(s, 74, 24), shop(s, dice, 4, 136, PINK)
    sign(s, 50, 104, 15, 88, PINK, (H, O, T, E, L))
    s.save(out / "predio1.png")
    # torre estreita com faixa de luz na quina
    s = Sheet(104, 256)
    tower(s, dice, 16, 40, 74, 18, (5, 10), 3, CREAM, lit=.5), s.box(30, 14, 44, 26, INK), s.box(31, 15, 12, 25, SIDE)
    s.box(43, 15, 30, 25, WALL), s.box(29, 12, 46, 3, LIGHTER), antenna(s, 58, 12, 10)
    s.box(35, 44, 2, 180, CYAN), s.glow(35, 44, 2, 180, CYAN, 4), shop(s, dice, 10, 84, CYAN, 26)
    s.save(out / "predio2.png")
    # galeria larga com letreiro no telhado
    s = Sheet(216, 176)
    tower(s, dice, 6, 50, 204, 30, (8, 9), 5, lit=.4)
    for x in (70, 100, 130, 160):
        s.box(x, 38, 2, 12, INK)
    s.box(56, 12, 118, 28, INK), s.box(58, 14, 114, 24, PINK), s.box(60, 16, 110, 20, (44, 14, 60))
    for n, glyph in enumerate((B, A, R)):
        for row, line in enumerate(glyph):
            for col, dot in enumerate(line):
                if dot == "#":
                    s.box(78 + n * 28 + col * 4, 18 + row * 3, 4, 3, CREAM)
    s.glow(56, 12, 118, 28, PINK, 6), tank(s, 182, 48), shop(s, dice, 8, 200, AMBER, 32)
    s.save(out / "predio3.png")
    # sobrado com varandas
    s = Sheet(128, 176)
    tower(s, dice, 10, 34, 108, 24, (8, 14), 7, lit=.55, bottom=30), tank(s, 88, 32)
    for y in range(34 + 25, 140, 19):
        s.box(38, y, 78, 2, INK), s.box(38, y - 4, 78, 1, EDGE)
        for x in range(40, 116, 5):
            s.box(x, y - 4, 1, 4, EDGE)
    sign(s, 14, 52, 13, 54, CYAN, (B, A, R)), shop(s, dice, 10, 108, CYAN, 26)
    s.save(out / "predio4.png")


if __name__ == "__main__":
    main()
