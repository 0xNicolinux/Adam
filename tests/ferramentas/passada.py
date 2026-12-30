"""Os movimentos dos bonecos de prova, feitos por conta: o pé que pisa não escorrega e as pernas obedecem a ele.

Quem usa: boneco.py, que os grava em um .glb, e folha.py, que os desenha quadro a quadro. Tudo em metros,
segundos e radianos; z é a frente, y é o alto.
"""
import math

COXA, CANELA, TORNOZELO = 0.43, 0.42, 0.08  # comprimento de cada osso e a altura do tornozelo com o pé no chão
PLANTA, CALCANHAR = 0.13, 0.06  # quanto a planta do pé está à frente do tornozelo, e o calcanhar atrás
PERNA = COXA + CANELA


def suave(t):
    t = min(max(t, 0.0), 1.0)
    return t * t * (3 - 2 * t)


def mistura(a, b, t):
    return a + (b - a) * t


def curva(pontos, t):
    """Passa por (instante, valor) sem quinas."""
    for (t0, a), (t1, b) in zip(pontos, pontos[1:]):
        if t <= t1:
            return mistura(a, b, suave((t - t0) / (t1 - t0)))
    return pontos[-1][1]


def perna(quadril, tornozelo):
    """Os giros da coxa e da canela, para a frente, que levam o tornozelo a um lugar (z, y)."""
    dz, dy = tornozelo[0] - quadril[0], tornozelo[1] - quadril[1]
    longe = min(max(math.hypot(dz, dy), 0.25), PERNA * 0.998)
    linha = math.atan2(dz, -dy)
    abre = math.acos((COXA ** 2 + longe ** 2 - CANELA ** 2) / (2 * COXA * longe))
    coxa = linha + abre
    joelho = (COXA * math.sin(coxa), -COXA * math.cos(coxa))
    return coxa, math.atan2(longe * math.sin(linha) - joelho[0], longe * math.cos(linha) + joelho[1])


class Passada:
    """Uma volta de andar ou correr: cada pé pisa por uma parte dela e passa pelo ar no resto."""

    def __init__(self, veloz, dura, apoio, ergue, sai, chega, adiante):
        self.veloz, self.dura, self.apoio, self.ergue = veloz, dura, apoio, ergue
        self.sai, self.chega = sai, chega  # inclinação do pé quando deixa o chão e quando o toca
        self.adiante = adiante  # onde pisa, à frente do quadril

    def no_chao(self, t):
        """O tornozelo (z, y) e a inclinação do pé, com t de 0 a 1 no apoio."""
        plano = self.adiante - self.veloz * self.dura * self.apoio * t
        toca = self.chega * (1 - suave(t / 0.22))
        solta = self.sai * suave((t - 0.45) / 0.55)
        giro = toca + solta
        # O calcanhar rola na chegada; a planta, na saída.
        eixo = -CALCANHAR if giro > 0 else PLANTA
        z, y = -eixo, TORNOZELO
        return (plano + eixo + z * math.cos(giro) - y * math.sin(giro),
                z * math.sin(giro) + y * math.cos(giro), giro)

    def pe(self, fase):
        fase %= 1
        if fase < self.apoio:
            return self.no_chao(fase / self.apoio)
        t = (fase - self.apoio) / (1 - self.apoio)
        a, b = self.no_chao(1), self.no_chao(0)
        # Sai e chega já com a velocidade do chão, para o pé não bater nele.
        rumo = -self.veloz * self.dura * (1 - self.apoio)
        h = ((2 * t ** 3 - 3 * t ** 2 + 1), (t ** 3 - 2 * t ** 2 + t), (-2 * t ** 3 + 3 * t ** 2), (t ** 3 - t ** 2))
        z = h[0] * a[0] + h[1] * rumo * 0.6 + h[2] * b[0] + h[3] * rumo * 0.6
        alto = mistura(a[1], b[1], suave(t)) + self.ergue * math.sin(math.pi * t ** 0.8) ** 2
        return z, alto, mistura(a[2], b[2], suave(t * 1.1))


ANDAR = Passada(veloz=1.5, dura=1.0, apoio=0.6, ergue=0.05, sai=-0.85, chega=0.32, adiante=0.36)
CORRER = Passada(veloz=5.0, dura=0.65, apoio=0.3, ergue=0.24, sai=-0.95, chega=0.1, adiante=0.36)


def quadril_de(passada, sobe, atraso):
    """A altura do quadril em cada fase: a maior que deixa os dois pés alcançarem o chão."""
    def onda(fase):
        return sobe * math.cos(4 * math.pi * (fase - atraso))
    base = min(
        math.sqrt((PERNA * 0.99) ** 2 - passada.pe(fase / 200 + lado)[0] ** 2) + passada.pe(fase / 200 + lado)[1]
        - onda(fase / 200)
        for fase in range(200) for lado in (0, 0.5) if (fase / 200 + lado) % 1 < passada.apoio)
    return lambda fase: base + onda(fase)
