"""Refaz as letras e o som da abertura da Adam, em src/app. Usa numpy, ImageMagick e ffmpeg.

    python3 tools/abertura.py letras JetBrainsMono-Bold.ttf
    python3 tools/abertura.py som PASTA

As letras são uma folha de 16 por 8 casas, na ordem de Pen::slot(). O som é montado só com gravações reais CC0,
guardadas em PASTA (as que faltarem são baixadas), e os instantes são os quadros de src/app/opening.hpp,
a 60 por segundo.
"""
import subprocess
import sys
import urllib.parse
import urllib.request
from pathlib import Path

import numpy as np

APP = Path(__file__).resolve().parent.parent / "src/app"
RATE = 48000
EXTRA = "áâãàçéêíóôõúñüÁÂÃÇÉÍÓ·"
BREATH, BITE, NAME, DIVE_AT, GAME = 344, 420, 442, 534, 596
LENGTH = GAME + 80

# A partitura. Ré maior; o motivo de A-D-A-M é Lá Ré Lá Mi.
# quadro: nota, volume, lado (-1 esquerda, 1 direita), quadro em que o abafador desce
PIANO = """
 16 D3 .20  .0 236     24 A4 .34 -.1 236     82 D5 .30  .1 236    146 A4 .26 -.1 250
152 F#3 .13 .1 300    236 D2 .22  .0 408
344 D3 .24 -.2 408    347 A3 .20  .0 408    350 E4 .18  .1 408    353 A4 .15  .2 408
442 A4 .55 -.2 500    449 D5 .55 -.1 505    456 A4 .50  .1 500    463 E5 .62  .2 660
486 D2 .42  .0 700    488 A2 .30 -.2 700    490 F#3 .30 -.1 700   492 D4 .30  .1 700    495 F#5 .34 .2 700
594 D2 .26  .0 700    594 D4 .22 -.2 700    594 A4 .20  .2 700
"""
HARPA = """
236 D2 .30 -.6    254 A2 .28 -.5    270 D3 .28 -.4    283 F#3 .27 -.3   294 A3 .27 -.2
304 D4 .28 -.1    312 E4 .26  .0    319 F#4 .26  .1   325 A4 .26  .2    330 D5 .25  .3
334 E5 .23  .4    338 F#5 .23  .5   342 A5 .24  .6
358 D6 .07 -.4    366 A5 .07  .4
"""
TACAS = """
344 D5 .09 -.5    346 F#4 .09 .5
"""
MORDIDA = ((14, .80, .0, 0), (13, .50, -.25, -1), (12, .40, .25, -2))  # gravação, volume, lado, semitons


def letras(fonte):
    casas = [chr(c) for c in range(32, 127)] + list(EXTRA)
    pedido = ["magick", "-size", "1216x1024", "xc:black", "-font", fonte, "-pointsize", "100", "-fill", "white"]
    for i, letra in enumerate(casas):
        texto = {"%": "%%", "\\": "\\\\", "@": "\\@"}.get(letra, letra)
        pedido += ["-annotate", f"+{i % 16 * 76 + 8}+{i // 16 * 128 + 100}", texto]
    pedido += ["-colorspace", "gray", "-alpha", "copy", "-fill", "white", "-colorize", "100",
               "-define", "png:color-type=6", "-strip", str(APP / "opening_letters.png")]
    subprocess.run(pedido, check=True)


VCSL = "https://raw.githubusercontent.com/sgossner/VCSL/master/"
PICLES = "https://archive.org/download/710593-strangehorizon-giltbronze-rain-2-13nov-2023/"
CORDAS = "Chordophones/"
# Notas gravadas que a partitura pode usar; a mais próxima é transposta, no máximo 2 semitons.
GRAVADAS = {
    "piano": "D2 A#1 F#2 G#2 D3 E3 F#3 G#3 A#3 C4 D4 E4 F#4 G#4 A#4 C5 D5 E5 F#5".split(),
    "harpa": "D2 A2 E3 G3 B3 D4 F4 A4 C5 E5 G5 B5 D6".split(),
}


def midi(nota):
    nome, oitava = nota[:-1], int(nota[-1])
    return 12 * (oitava + 1) + "C D EF G A B".index(nome[0]) + nome.count("#")


def abre(pasta, origem):
    """Lê uma gravação em estéreo, baixando antes se ela não estiver na pasta."""
    arquivo = pasta / origem.rsplit("/", 1)[-1].replace("#", "s")
    if not arquivo.exists():
        pedido = urllib.request.Request(urllib.parse.quote(origem, safe=":/"), headers={"User-Agent": "abertura"})
        with urllib.request.urlopen(pedido, timeout=60) as resposta:
            dados = resposta.read()
        arquivo.write_bytes(dados)
    cru = subprocess.run(["ffmpeg", "-v", "error", "-i", arquivo, "-f", "f32le", "-ac", "2", "-ar", str(RATE), "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(cru, np.float32).reshape(-1, 2).astype(float)


def ataque(som, limiar):
    """Corta o que vem antes do ataque: a primeira amostra que passa de limiar vezes o pico."""
    nivel = np.abs(som).max(1)
    i = max(0, int(np.argmax(nivel > limiar * nivel.max())) - RATE // 500)
    som = som[i:].copy()
    som[: RATE // 500] *= np.linspace(0, 1, RATE // 500)[:, None]
    return som


def envelope(som):
    """O volume médio em janelas de 50 ms."""
    janela = RATE // 20
    soma = np.concatenate(([0], np.cumsum((som ** 2).mean(1))))
    return np.sqrt(np.maximum(soma[janela:] - soma[:-janela], 0) / janela)


def nivela(som):
    """Deixa o trecho mais forte com o mesmo volume médio em todas as gravações."""
    return som * (0.25 / envelope(som).max())


def transpoe(som, semitons):
    posicoes = np.arange(0, len(som) - 1, 2 ** (semitons / 12))
    return np.stack([np.interp(posicoes, np.arange(len(som)), som[:, c]) for c in (0, 1)], 1)


def instrumento(pasta, nome, nota):
    base = min(GRAVADAS[nome], key=lambda g: abs(midi(g) - midi(nota)))
    semitons = midi(nota) - midi(base)
    assert abs(semitons) <= 2, (nome, nota)
    if nome == "piano":
        origem = f"{VCSL}{CORDAS}Zithers/Grand Piano, Steinway B/Sus/JHPiano_Sus_Close_{base}_vl2_rr1.wav"
    else:
        origem = f"{VCSL}{CORDAS}Composite Chordophones/Concert Harp/KSHarp_{base}_mf1.wav"
    return nivela(transpoe(ataque(abre(pasta, origem), 0.05)[: 12 * RATE], semitons))


def amostra(quadro):
    return round(quadro * RATE / 60)


def soma(faixa, quadro, som, volume, lado=0.0, ate=None, solta=18):
    """Põe um som em um quadro. Em `ate`, ele começa a ser abafado, por `solta` quadros."""
    i = amostra(quadro)
    som = som[: len(faixa) - i].copy()
    if ate is not None:
        t = np.arange(len(som)) + i
        som *= (np.clip(1 - (t - amostra(ate)) / amostra(solta), 0, 1) ** 2)[:, None]
    som *= np.minimum(1, (1 + np.array([-lado, lado]))) * volume
    faixa[i:i + len(som)] += som


def eventos(tabela, colunas):
    campos = tabela.split()
    return [campos[i:i + colunas] for i in range(0, len(campos), colunas)]


def agudos(som, corte):
    """Tira o que está abaixo de corte, com borda suave."""
    f = np.fft.rfftfreq(len(som), 1 / RATE) + 1e-9
    return np.fft.irfft(np.fft.rfft(som, axis=0) / np.sqrt(1 + (corte / f) ** 8)[:, None], len(som), axis=0)


def sala(som):
    """Reverberação discreta: convolução com ruído que morre."""
    n = int(1.6 * RATE)
    t = np.arange(n) / RATE
    rng = np.random.default_rng(1)
    tamanho = len(som) + n
    f = np.fft.rfftfreq(n, 1 / RATE) + 1e-9
    fora = som.copy()
    for lado in range(2):
        cauda = rng.standard_normal(n) * np.exp(-t * 4.2) * np.clip((t - 0.015) / 0.02, 0, 1)
        cauda = np.fft.irfft(np.fft.rfft(cauda) / np.sqrt((1 + (300 / f) ** 4) * (1 + (f / 4500) ** 4)), n)
        cauda /= np.sqrt((cauda ** 2).sum())
        fora[:, lado] += 0.16 * np.fft.irfft(np.fft.rfft(som[:, lado], tamanho) * np.fft.rfft(cauda, tamanho),
                                             tamanho)[: len(som)]
    return fora


def compoe(pasta):
    tamanho = (amostra(LENGTH), 2)
    antes, mordida, depois = np.zeros(tamanho), np.zeros(tamanho), np.zeros(tamanho)

    for quadro, nota, volume, lado, ate in eventos(PIANO, 5):
        soma(antes if int(quadro) < BITE else depois, int(quadro), instrumento(pasta, "piano", nota),
             float(volume), float(lado), int(ate))
    for quadro, nota, volume, lado in eventos(HARPA, 4):
        soma(antes, int(quadro), instrumento(pasta, "harpa", nota), float(volume), float(lado))
    for quadro, nota, volume, lado in eventos(TACAS, 4):
        copo, resto = {"D5": ("glass4", "D5_Slow_2"), "F#4": ("glass2", "F#4_Slow_1")}[nota]
        som = abre(pasta, f"{VCSL}Idiophones/Friction Idiophones/Wine Glasses/Sustains/Slow/{copo}_{resto}_Main.wav")
        som = nivela(som[RATE: 4 * RATE])
        som *= np.clip(np.arange(len(som)) / (0.6 * RATE), 0, 1)[:, None]
        soma(antes, int(quadro), som, float(volume), float(lado), 404, 8)

    for numero, volume, lado, semitons in MORDIDA:
        indice = {12: 709123, 13: 709124, 14: 709125}[numero]
        som = ataque(abre(pasta, f"{PICLES}{indice}__strangehorizon__eating_a_pickle_{numero}.flac"), 0.45)
        som = transpoe(som, semitons)
        soma(mordida, BITE, som / np.abs(som).max(), volume, lado)

    membranas = f"{VCSL}Membranophones/Struck Membranophones/Bass Drum 2/bassdrum_hit_"
    bumbo = ataque(abre(pasta, membranas + "mf1.wav"), 0.1)
    bumbo /= np.abs(bumbo).max()
    soma(mordida, BITE, bumbo, 0.22, ate=450, solta=30)
    soma(depois, GAME - 2, bumbo, 0.34)

    prato = abre(pasta, f"{VCSL}Idiophones/Struck Idiophones/Suspended Cymbal 1/susCymb1_cresc_1.5s.wav")
    apice = int(np.argmax(envelope(agudos(prato, 1500)))) + RATE // 40  # pelo brilho, e não pelo grave
    comeco = apice - amostra(GAME - 2 - DIVE_AT)
    prato = nivela(prato[comeco:].copy())
    prato[: RATE // 4] *= np.linspace(0, 1, RATE // 4)[:, None] ** 2
    soma(depois, DIVE_AT, prato, 0.36, ate=GAME + 6, solta=74)

    # A cauda cede antes da mordida, para ela cair no silêncio.
    quadros = np.arange(amostra(LENGTH)) * 60 / RATE
    antes = sala(antes) * np.interp(quadros, [398, 410, BITE, 450], [1, 0.04, 0.02, 0])[:, None]
    faixa = antes + 0.82 * mordida + 0.06 * sala(mordida) + sala(depois)
    fim = RATE // 2
    faixa[-fim:] *= np.linspace(1, 0, fim)[:, None] ** 2
    return agudos(faixa, 30)  # o ronco das gravações


def mede(faixa):
    """Volume integrado (LUFS) e pico real (dBTP), pelo ebur128 do ffmpeg."""
    saida = subprocess.run(["ffmpeg", "-hide_banner", "-f", "f64le", "-ar", str(RATE), "-ac", "2", "-i", "-",
                            "-af", "ebur128=peak=true", "-f", "null", "-"],
                           input=faixa.astype("<f8").tobytes(), capture_output=True, check=True).stderr.decode()
    resumo = saida[saida.rindex("Summary:"):].split()
    return float(resumo[resumo.index("I:") + 1]), float(resumo[resumo.index("Peak:") + 1])


def som(pasta):
    pasta.mkdir(parents=True, exist_ok=True)
    faixa = compoe(pasta)
    volume, pico = mede(faixa)
    faixa *= 10 ** (min(-20 - volume, -1.7 - pico) / 20)  # só ganho, sem saturar
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f64le", "-ar", str(RATE), "-ac", "2", "-i", "-",
                    "-sample_fmt", "s16", "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact",
                    "-compression_level", "12", APP / "opening_sound.flac"],
                   input=faixa.astype("<f8").tobytes(), check=True)
    volume, pico = mede(faixa)
    nivel = np.abs(faixa.mean(1))
    i = amostra(BITE)
    print(f"{volume:.1f} LUFS, pico real {pico:.1f} dBTP, mordida {nivel[i:i + amostra(4)].max():.3f}, "
          f"12 quadros antes {nivel[i - amostra(12):i].max():.3f}, até a mordida {nivel[:i].max():.3f}, "
          f"depois {nivel[amostra(BITE + 8):].max():.3f}")


if __name__ == "__main__":
    if sys.argv[1:2] == ["letras"] and len(sys.argv) == 3:
        letras(sys.argv[2])
    elif sys.argv[1:2] == ["som"] and len(sys.argv) == 3:
        som(Path(sys.argv[2]))
    else:
        sys.exit(__doc__)
