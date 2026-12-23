"""Junta os sprites renderizados, os fundos e as texturas em assets/ (Pillow e numpy).

    python arte/folhas.py pasta_com_as_fontes

A lista de fontes, com autor e licença, está em assets/CREDITOS.md.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

SRC, OUT = Path(sys.argv[1]), Path(__file__).resolve().parents[1] / "assets"
OUT.mkdir(exist_ok=True)
rng = np.random.default_rng(5)


def load(path):
    found = sorted(SRC.glob(path))
    assert found, path
    return Image.open(found[0]).convert("RGBA")


def pixels(image, colors, outline=None):
    """Alfa sem meio-termo, poucas cores e contorno escuro: o render vira pixel art."""
    a = np.asarray(image).astype(int)
    solid = a[..., 3] > 110
    rgb = Image.fromarray(np.where(solid[..., None], a[..., :3], 0).astype("uint8"))
    rgb = rgb.quantize(colors, Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert("RGB")
    out = np.dstack([np.asarray(rgb), np.where(solid, 255, 0)]).astype("uint8")
    if outline:
        grown = np.asarray(Image.fromarray((solid * 255).astype("uint8")).filter(ImageFilter.MaxFilter(3))) > 0
        cross = np.zeros_like(solid)
        cross[1:] |= solid[:-1]; cross[:-1] |= solid[1:]; cross[:, 1:] |= solid[:, :-1]; cross[:, :-1] |= solid[:, 1:]
        out[cross & grown & ~solid] = (*outline, 255)
    return Image.fromarray(out)


def frames(image, w, h, colors, outline):
    """Paleta única para a folha, mas contorno quadro a quadro, para não vazar para o vizinho."""
    image = pixels(image, colors)
    for y in range(0, image.height, h):
        for x in range(0, image.width, w):
            image.paste(pixels(image.crop((x, y, x + w, y + h)), 255, outline), (x, y))
    return image


def half(image):
    """Metade do tamanho sem perder a silhueta."""
    a = np.asarray(image).astype(float)
    h, w = a.shape[0] // 2 * 2, a.shape[1] // 2 * 2
    a = a[:h, :w].reshape(h // 2, 2, w // 2, 2, 4)
    alpha = a[..., 3:]
    total = alpha.sum((1, 3))
    rgb = (a[..., :3] * alpha).sum((1, 3)) / np.maximum(total, 1)
    return Image.fromarray(np.dstack([rgb, np.where(total[..., 0] >= 440, 255, 0)]).astype("uint8"))


# --- Carros: 13 ângulos × (normal, freio), e embaixo as versões 1/2, 1/4 e 1/8
def cars():
    for model in ("vulto", "raia", "tatu", "cometa"):
        for n in (1, 2, 3):
            sheet = Image.new("RGBA", (13 * 176, 192))
            for brake in (0, 1):
                for k in range(13):
                    sheet.paste(load(f"c3/{model}{n}_{brake}{k:02}.png"), (k * 176, brake * 96))
            sheet = frames(sheet, 176, 96, 40, (18, 14, 30))
            whole = Image.new("RGBA", (2288, 360))
            y = 0
            for _ in range(4):
                whole.paste(sheet, (0, y))
                y += sheet.height
                sheet = half(sheet)
            whole.save(OUT / f"{model}{n}.png")
        turn = Image.new("RGBA", (8 * 176, 192))
        for k in range(16):
            turn.paste(load(f"c3/{model}_giro{k:02}.png"), (k % 8 * 176, k // 8 * 96))
        frames(turn, 176, 96, 48, (18, 14, 30)).save(OUT / f"{model}_giro.png")


# --- Beira da estrada: cada sprite com versões 1/2, 1/4 e 1/8 lado a lado
def strip(name, image):
    image = image.crop(image.getchannel("A").getbbox())
    w, h = image.width // 8 * 8 + 8, image.height // 8 * 8 + 8
    base = Image.new("RGBA", (w, h))
    base.paste(image, ((w - image.width) // 2, h - image.height))
    whole, x = Image.new("RGBA", (w * 15 // 8, h)), 0
    for _ in range(4):
        whole.paste(base, (x, 0))
        x += base.width
        base = half(base)
    whole.save(OUT / f"{name}.png")
    print(f'  {name} = {{w={w}, h={h}}},')


def recolor(image, dark, light, power=1.0):
    a = np.asarray(image).astype(float)
    t = ((a[..., :3] @ [.3, .59, .11]) / 255) ** power
    rgb = np.array(dark) * (1 - t[..., None]) + np.array(light) * t[..., None]
    return Image.fromarray(np.dstack([rgb, a[..., 3]]).clip(0, 255).astype("uint8"))


def scenery():
    for name in ("arvore1", "arvore2", "moita1", "pedra1", "torta1", "torta2", "seca1", "pedra2", "pinho1",
                 "pinho2", "seca2", "pedra3", "samambaia"):
        strip(name, pixels(load(f"p/{name}.png"), 24, (24, 18, 34)))
    strip("capim", pixels(recolor(load("p/moita2.png"), (60, 20, 40), (255, 170, 80)), 12, (40, 16, 34)))
    strip("abeto", load("d/x/magical*/M*/Layers/tree.png"))
    strip("palmeira", load("d/x/miami*/M*/Layers/palm-tree.png"))
    strip("poste", load("d/x/miami*/M*/Layers/highway.png").crop((262, 40, 284, 160)))
    for n in (1, 2, 3, 4):  # janelas acesas, parede quase preta
        a = np.asarray(load(f"p/predio{n}.png")).astype(int).copy()
        r, g, b = a[..., 0], a[..., 1], a[..., 2]
        glass = (b > r * 1.6) & (b > 90)
        ys, xs = np.indices(glass.shape)
        lit = rng.random((60, 60))[ys // 14 % 60, xs // 17 % 60]
        wall = np.asarray(recolor(Image.fromarray(a.astype("uint8")), (14, 8, 44), (112, 46, 150))).astype(int)
        for cut, tone in ((0, (34, 26, 92)), (.45, (255, 158, 84)), (.75, (255, 92, 138)), (.9, (120, 226, 240))):
            pick = glass & (lit >= cut)
            wall[pick, :3] = tone
        strip(f"predio{n}", pixels(Image.fromarray(wall.astype("uint8")), 14, (10, 6, 30)))


# --- Fundos: céu opaco e serra com transparência. A linha do horizonte fica em y=150 de 200
def tile(image, width):
    whole = Image.new("RGBA", (width, image.height))
    for x in range(0, width, image.width):
        whole.paste(image, (x, 0))
    return whole


def shifted(image, dy, height=200):
    """Desce a imagem dy e repete a primeira e a última linha no que faltar."""
    a = np.asarray(image)
    rows = np.clip(np.arange(height) - dy, 0, a.shape[0] - 1)
    return Image.fromarray(a[rows])


def flat(name, image):
    image.convert("RGB").quantize(64, dither=Image.Dither.NONE).save(OUT / f"{name}.png")


def backgrounds():
    magic, miami = "d/x/magical*/M*/Layers/", "d/x/miami*/M*/Layers/"
    cloud, dusk = "d/x/background*/B*/Layers/", "d/x/parallax_mountain*/p*/layers/parallax-mountain-"
    flat("ceu_dia", tile(shifted(load(magic + "back.png"), 34), 560))
    shifted(tile(load(magic + "middle.png"), 576), 14).save(OUT / "serra_dia.png")

    sky = shifted(load(cloud + "Background02.png"), 6)
    for name, x, y in (("Cloud02", 0, 14), ("Cloud01", 0, -6), ("Cloud03", 0, -10)):
        layer = load(cloud + f"{name}.png")
        sky.alpha_composite(layer.crop((0, max(0, -y), 270, 170)), (x, max(0, y)))
    flat("ceu_poente", tile(sky, 540))
    hills = Image.new("RGBA", (540, 170))
    side = load(cloud + "BackgroundMuntain02.png")
    hills.paste(side, (0, 0))
    hills.paste(side.transpose(Image.Transpose.FLIP_LEFT_RIGHT), (270, 0))
    recolor(shifted(hills, 12), (46, 10, 58), (250, 120, 90), .8).save(OUT / "serra_poente.png")

    ys = np.linspace(0, 1, 9)[np.minimum(np.arange(200) // 19, 8)][:, None, None]
    grey = np.array([58, 70, 92]) * (1 - ys) + np.array([150, 164, 176]) * ys
    sky = Image.fromarray(np.dstack([np.repeat(grey, 540, 1), np.full((200, 540), 255)]).astype("uint8"))
    for n, (x, y, dark, light) in enumerate(((0, -20, (40, 50, 70), (92, 104, 126)), (150, 6, (60, 72, 94), (120, 134, 152)),
                                             (0, 34, (92, 106, 124), (150, 164, 178)))):
        layer = recolor(load(cloud + f"{('Clouds04', 'Cloud02', 'Clouds04')[n]}.png"), dark, light)
        sky.alpha_composite(Image.fromarray(np.roll(np.asarray(tile(layer, 540)), x, 1)).crop((0, max(0, -y), 540, 170)), (0, max(0, y)))
    flat("ceu_chuva", sky)
    far = recolor(tile(load(dusk + "montain-far.png"), 544), (84, 98, 120), (140, 156, 172))
    near = recolor(load(dusk + "mountains.png"), (40, 54, 70), (92, 112, 128))
    trees = recolor(load(dusk + "trees.png"), (18, 34, 38), (60, 90, 84))
    whole = Image.new("RGBA", (544, 200))
    whole.alpha_composite(shifted(far, 6))
    whole.alpha_composite(shifted(near, 8))
    whole.alpha_composite(shifted(trees, 2))
    whole.save(OUT / "serra_chuva.png")

    flat("ceu_noite", tile(shifted(load(miami + "back.png"), 31), 672))
    shifted(tile(load(miami + "buildings.png"), 768), 22).save(OUT / "serra_noite.png")


# --- Chão e pista: por distância (largura) e por velocidade de passagem (altura).
# Cada arquivo tem as 9 versões de altura empilhadas: 256, 128, ... 1 linhas, sempre 24 m.
def stack(a):
    rows = [a]
    while rows[-1].shape[0] > 1:
        r = rows[-1]
        rows.append((r[::2] + r[1::2]) / 2)
    return np.vstack(rows)


def premultiply(a):
    return np.dstack([a[..., :3] * a[..., 3:] / 255, a[..., 3:]])


def surface(path, size, dark, light, contrast=1.0):
    g = np.asarray(load(path).convert("L").resize(size, Image.Resampling.BOX)).astype(float)
    g = np.clip((g - g.mean()) / (g.std() * 4) * contrast + .5, 0, 1)
    g = np.round(g * 5) / 5  # seis tons: textura de pixel, não de foto
    return np.array(dark) * (1 - g[..., None]) + np.array(light) * g[..., None]


THEMES = {
    "dia": ("Grass001", (30, 104, 52), (110, 186, 66), (84, 88, 104), (118, 122, 136), (214, 44, 50), (244, 240, 232), (250, 250, 244)),
    "poente": ("Ground048", (120, 48, 62), (226, 128, 84), (74, 52, 82), (112, 78, 106), (250, 176, 60), (98, 30, 72), (255, 226, 170)),
    "chuva": ("Ground037", (30, 56, 54), (84, 116, 88), (46, 56, 74), (92, 108, 128), (196, 170, 60), (40, 44, 56), (214, 224, 230)),
    "noite": ("PavingStones092", (20, 14, 62), (66, 36, 120), (34, 24, 70), (70, 48, 118), (255, 74, 148), (60, 220, 236), (255, 190, 236)),
}


def grounds():
    for name, (ground, g0, g1, r0, r1, rumble_a, rumble_b, paint) in THEMES.items():
        base = surface(f"tex/{ground}/*Color.jpg", (512, 256), g0, g1, .9)
        band = np.where(np.arange(256) < 128, 1.0, .88)[:, None, None]
        base = base * band
        for level in range(8):
            a = base
            for _ in range(level):
                a = (a[:, ::2] + a[:, 1::2]) / 2
            wide = np.hstack([a] * (1024 // a.shape[1] + 1))
            image = Image.fromarray(stack(wide).clip(0, 255).astype("uint8"))
            image.quantize(40, dither=Image.Dither.NONE).save(OUT / f"chao_{name}{level}.png")

        # pista: u de -1,25 a 1,25 em 640 pontos; a borda da faixa está em ±1
        tarmac = np.tile(surface("tex/Asphalt025C/*Color.jpg", (320, 256), r0, r1, .8), (1, 2, 1))
        u = np.abs((np.arange(640) + .5) / 256 - 1.25)[None, :]
        side = (np.arange(640) + .5) / 256 - 1.25
        v = np.arange(256)[:, None]
        tarmac *= np.where(v < 128, 1.0, .95)[..., None]
        # marcas de pneu no meio de cada faixa
        for lane in (-.667, 0, .667):
            for wheel in (-.13, .13):
                tarmac *= 1 - .13 * np.exp(-(((side - lane - wheel) / .05) ** 2))[None, :, None]
        a = np.dstack([tarmac, np.full((256, 640), 255.)])
        line = (np.abs(u - .333) < .016) & (v % 128 < 56)
        a[line | ((u > .925) & (u < .96)) & np.ones((256, 1), bool)] = (*paint, 255)
        curb = (u > 1) & (u < 1.13)
        a[curb & (v % 64 < 32)] = (*rumble_a, 255)
        a[curb & (v % 64 >= 32)] = (*rumble_b, 255)
        edge = 1.13 + rng.random((64, 1)).repeat(4, 0) * .07
        rough = (u >= 1.13) & (u < edge)
        a[rough] = np.dstack([np.broadcast_to(np.array(g0) * .8, (256, 640, 3)), np.full((256, 640), 255.)])[rough]
        a[u >= np.maximum(edge, 1.13)] = 0
        a = premultiply(a)
        for level in range(7):
            b = a
            for _ in range(level):
                b = (b[:, ::2] + b[:, 1::2]) / 2
            whole = stack(b)
            alpha = whole[..., 3:]
            whole = np.dstack([whole[..., :3] * 255 / np.maximum(alpha, 1), alpha])
            Image.fromarray(whole.clip(0, 255).astype("uint8")).save(OUT / f"pista_{name}{level}.png")


for part in (cars, scenery, backgrounds, grounds):
    part()
