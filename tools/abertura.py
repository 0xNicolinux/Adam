"""Refaz as letras e o som da abertura da Adam, em src/app. Usa numpy, ImageMagick e ffmpeg.

    python3 tools/abertura.py letras JetBrainsMono-Bold.ttf
    python3 tools/abertura.py som

As letras são uma folha de 16 por 8 casas, na ordem de Pen::slot(). O som é feito por conta, sem nenhuma
gravação, e os instantes são os quadros de src/app/opening.hpp, a 60 por segundo.
"""
import subprocess
import sys
from pathlib import Path

import numpy as np

APP = Path(__file__).resolve().parent.parent / "src/app"
RATE = 48000
EXTRA = "áâãàçéêíóôõúñüÁÂÃÇÉÍÓ·"
BREATH, BITE, NAME, DIVE_AT, GAME = 168, 244, 266, 358, 420
LENGTH = GAME + 80

# A partitura. Ré maior; o motivo de A-D-A-M é Lá Ré Lá Mi. Poucas notas, e silêncio entre elas.
# quadro: nota, força, lado (-1 esquerda, 1 direita), quadro em que o abafador desce
PIANO = """
 14 A4 .30 -.15 150     52 D5 .26  .15 150
104 A4 .20 -.10 232    104 D3 .22  .00 232
168 F#4 .24 -.20 236   171 D3 .26  .00 236    176 A3 .18  .10 236
266 A4 .46 -.20 420    276 D5 .44 -.05 420    290 A4 .36  .05 420   308 E5 .50  .20 500
312 D3 .32 -.10 500    316 A3 .22  .00 500    320 F#4 .20  .10 500
418 D2 .26  .00 500    420 D3 .22 -.10 500    424 A3 .16  .10 500   430 D4 .15  .00 500
"""


def letras(fonte):
    casas = [chr(c) for c in range(32, 127)] + list(EXTRA)
    pedido = ["magick", "-size", "1216x1024", "xc:black", "-font", fonte, "-pointsize", "100", "-fill", "white"]
    for i, letra in enumerate(casas):
        texto = {"%": "%%", "\\": "\\\\", "@": "\\@"}.get(letra, letra)
        pedido += ["-annotate", f"+{i % 16 * 76 + 8}+{i // 16 * 128 + 100}", texto]
    pedido += ["-colorspace", "gray", "-alpha", "copy", "-fill", "white", "-colorize", "100",
               "-define", "png:color-type=6", "-strip", str(APP / "opening_letters.png")]
    subprocess.run(pedido, check=True)


def midi(nota):
    nome, oitava = nota[:-1], int(nota[-1])
    return 12 * (oitava + 1) + "C D EF G A B".index(nome[0]) + nome.count("#")


def ruido(n, curva, semente):
    """Ruído de volume médio 1 com esta cor: curva(f) diz quanto há de cada frequência."""
    f = np.fft.rfftfreq(n, 1 / RATE) + 1e-9
    fase = np.random.default_rng(semente).uniform(-np.pi, np.pi, len(f))
    som = np.fft.irfft(curva(f) * np.exp(1j * fase), n)
    return som / np.sqrt((som ** 2).mean())


def faixa_de(centro, q):
    return lambda f: 1 / np.sqrt(1 + (q * (f / centro - centro / f)) ** 2)


def piano(nota, forca):
    """Um piano de armário com feltro, ouvido de perto: a soma dos modos da corda, que decaem cada um no seu tempo, a madeira
    que o martelo bate e a tecla que volta."""
    m = midi(nota)
    base, rng = 440 * 2 ** ((m - 69) / 12), np.random.default_rng(m)
    rigida = np.interp(m, [33, 60, 84], [1e-4, 4e-4, 3e-3])
    morre = np.interp(m, [33, 60, 72, 84], [6.0, 3.4, 2.4, 1.4])
    t = np.arange(int(7 * RATE)) / RATE
    corte = 520 + 1900 * forca ** 1.3
    som = np.zeros((len(t), 2))
    for n in range(1, 50):
        f = n * base * np.sqrt(1 + rigida * n * n)
        if f > 5000:
            break
        a = abs(np.sin(n * np.pi / 8.3)) / n ** 0.9 / np.sqrt(1 + (f / corte) ** 4) * rng.uniform(0.85, 1.15)
        k = morre / (1 + 0.12 * n)
        cai = 0.8 * 10 ** (-3 * t / k) + 0.2 * 10 ** (-3 * t / (4 * k))
        for lado in (0, 1):  # as três cordas não batem iguais nos dois ouvidos
            for desvio in (-0.8, 0.1, 1.0):
                som[:, lado] += a * cai * np.sin(2 * np.pi * f * 2 ** (desvio / 1200) * t + rng.uniform(-0.5, 0.5))
    som /= np.abs(som).max()
    feltro = ruido(len(t), faixa_de(210, 0.8), m) * 10 ** (-3 * t / 0.06)
    dedo = ruido(len(t), faixa_de(1700, 0.7), m + 1) * 10 ** (-3 * t / 0.02)
    som += (0.05 * feltro + 0.012 * dedo)[:, None]
    return som * np.minimum(t / 0.004, 1)[:, None]


def sopro():
    """O sopro que acende a maçã: ar entre os lábios, sem nota."""
    n = amostra(66)
    t = np.linspace(0, 1, n)
    boca = np.stack([ruido(n, lambda f: faixa_de(620, 0.9)(f) + 0.45 * faixa_de(2100, 0.8)(f), s) for s in (3, 4)], 1)
    boca = 0.75 * boca + 0.25 * boca[:, ::-1]
    return boca * (np.sin(np.pi * t ** 0.6) ** 2)[:, None]


def mordida():
    """Os dentes entram na casca, a polpa quebra em centenas de estalos e o pedaço se solta. Bem perto do microfone."""
    n = int(0.62 * RATE)
    t, rng = np.arange(n) / RATE, np.random.default_rng(12)
    som = np.zeros((n + RATE // 10, 2))
    for i in range(420):
        # Primeiro a casca, de uma vez; depois a polpa, em três puxadas que rareiam.
        onde = abs(rng.normal(0, 0.010)) if i < 70 else rng.choice([0.045, 0.10, 0.175], p=[.45, .35, .2]) + rng.normal(0, 0.017)
        onde = max(0.0, onde)
        f, dura = np.exp(rng.uniform(np.log(700), np.log(5200))), rng.uniform(0.0012, 0.006)
        k = int(dura * 7 * RATE)
        u = np.arange(k) / RATE
        grao = np.sin(2 * np.pi * f * u * (1 - 6 * u) + rng.uniform(0, 6)) * np.exp(-u / dura) + 0.5 * rng.normal(size=k) * np.exp(-u / dura * 2)
        j, lado = int(onde * RATE), rng.uniform(0.25, 0.75)
        som[j:j + k] += grao[:, None] * [1 - lado, lado] * rng.pareto(2.4) * np.exp(-onde * 6)
    som = som[:n]
    som /= np.sort(np.abs(som).max(1))[-n // 400]
    # O osso da mandíbula: um baque curto e surdo, que se sente mais do que se ouve.
    baque = np.sin(2 * np.pi * np.cumsum(70 + 110 * np.exp(-t / 0.012)) / RATE) * np.exp(-t / 0.045)
    suco = ruido(n, faixa_de(1500, 0.6), 8) * np.exp(-((t - 0.13) / 0.06) ** 2)
    som = np.tanh(1.1 * som) + (0.75 * baque + 0.05 * suco)[:, None]
    return som / np.abs(som).max()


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


def fita(som):
    """Uma fita velha: a rotação passeia um nada e o agudo se arredonda. É o que faz o piano parecer uma lembrança."""
    n = len(som)
    t = np.arange(n) / RATE
    onde = np.arange(n) + 26 * np.sin(2 * np.pi * 0.55 * t) + 9 * np.sin(2 * np.pi * 1.7 * t + 1) + 1.0 * np.sin(2 * np.pi * 7.3 * t)
    som = np.stack([np.interp(onde, np.arange(n), som[:, c]) for c in (0, 1)], 1)
    f = np.fft.rfftfreq(n, 1 / RATE)
    return np.fft.irfft(np.fft.rfft(som, axis=0) / np.sqrt(1 + (f / 4600) ** 4)[:, None], n, axis=0)


def compoe():
    tamanho = (amostra(LENGTH), 2)
    antes, dente, depois = np.zeros(tamanho), np.zeros(tamanho), np.zeros(tamanho)
    for quadro, nota, forca, lado, ate in eventos(PIANO, 5):
        soma(antes if int(quadro) < BITE else depois, int(quadro), piano(nota, float(forca)), float(forca) ** 0.8,
             float(lado), int(ate), 24)
    soma(antes, BREATH - 14, sopro(), 0.045)
    soma(dente, BITE, mordida(), 0.66)
    # A câmera entra pela mordida: só ar, que vem de longe e se abre no jogo.
    n = amostra(GAME + 30 - DIVE_AT)
    u = np.linspace(0, 1, n)
    vento = np.stack([ruido(n, lambda f: faixa_de(420, 0.6)(f) + 0.2 * faixa_de(1600, 0.7)(f), s) for s in (5, 6)], 1)
    soma(depois, DIVE_AT, vento * (np.interp(u, [0, 0.67, 1], [0, 1, 0]) ** 2)[:, None], 0.055)

    # A cauda cede antes da mordida, para ela cair no silêncio.
    quadros = np.arange(amostra(LENGTH)) * 60 / RATE
    antes = sala(fita(antes)) * np.interp(quadros, [222, 236, BITE, 274], [1, 0.05, 0.02, 0])[:, None]
    faixa = antes + dente + 0.05 * sala(dente) + 0.78 * sala(fita(depois))
    fim = RATE // 2
    faixa[-fim:] *= np.linspace(1, 0, fim)[:, None] ** 2
    return agudos(faixa, 30)


def mede(faixa):
    """Volume integrado (LUFS) e pico real (dBTP), pelo ebur128 do ffmpeg."""
    saida = subprocess.run(["ffmpeg", "-hide_banner", "-f", "f64le", "-ar", str(RATE), "-ac", "2", "-i", "-",
                            "-af", "ebur128=peak=true", "-f", "null", "-"],
                           input=faixa.astype("<f8").tobytes(), capture_output=True, check=True).stderr.decode()
    resumo = saida[saida.rindex("Summary:"):].split()
    return float(resumo[resumo.index("I:") + 1]), float(resumo[resumo.index("Peak:") + 1])


def som():
    faixa = compoe()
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
    elif sys.argv[1:] == ["som"]:
        som()
    else:
        sys.exit(__doc__)
