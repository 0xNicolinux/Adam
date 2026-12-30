"""Faz boneco.glb, o manequim da prova de movimentos em 3D. Rode na raiz: python3 tests/ferramentas/boneco.py

É arte da própria Adam, sob a licença do repositório. Só formas simples: cada peça segue um osso só.
"""
import json
import math
import struct
from pathlib import Path

from passada import ANDAR, CANELA, CORRER, COXA, TORNOZELO, curva, mistura, perna, quadril_de, suave

QUADRIL = TORNOZELO + COXA + CANELA - 0.01
# nome: (pai, lugar no modelo em repouso). O lado esquerdo é +x, porque ele olha para +z.
OSSOS = {
    "root": (None, (0, 0, 0)),
    "hips": ("root", (0, QUADRIL, 0)),
    "spine": ("hips", (0, 1.06, 0)),
    "chest": ("spine", (0, 1.22, 0)),
    "neck": ("chest", (0, 1.47, 0)),
    "head": ("neck", (0, 1.55, 0)),
}
for lado, x in (("L", 1), ("R", -1)):
    OSSOS |= {
        f"arm.{lado}": ("chest", (0.205 * x, 1.41, 0)),
        f"forearm.{lado}": (f"arm.{lado}", (0.205 * x, 1.13, 0)),
        f"hand.{lado}": (f"forearm.{lado}", (0.205 * x, 0.88, 0)),
        f"thigh.{lado}": ("hips", (0.095 * x, QUADRIL, 0)),
        f"shin.{lado}": (f"thigh.{lado}", (0.095 * x, QUADRIL - COXA, 0)),
        f"foot.{lado}": (f"shin.{lado}", (0.095 * x, QUADRIL - COXA - CANELA, 0)),
    }
NOMES = list(OSSOS)


def vezes(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def contra(q):
    return (-q[0], -q[1], -q[2], q[3])


def gira(q, v):
    return vezes(vezes(q, (*v, 0)), contra(q))[:3]


def giro(x=0.0, y=0.0, z=0.0):
    """x inclina para a frente, y vira para a esquerda, z tomba para a direita dele."""
    def um(eixo, angulo):
        s = math.sin(angulo / 2)
        return (eixo[0] * s, eixo[1] * s, eixo[2] * s, math.cos(angulo / 2))
    return vezes(um((0, 1, 0), y), vezes(um((1, 0, 0), x), um((0, 0, 1), z)))


def mais(a, b):
    return tuple(p + q for p, q in zip(a, b))


def menos(a, b):
    return tuple(p - q for p, q in zip(a, b))


class Pose:
    """giros são em relação ao pai; as pernas saem de onde cada pé está."""

    def __init__(self, quadril, giros, pes):
        self.local = {nome: (menos(lugar, OSSOS[pai][1]) if pai else lugar, giros.get(nome, giro()))
                      for nome, (pai, lugar) in OSSOS.items()}
        self.local["hips"] = (quadril, self.local["hips"][1])
        bacia = self.local["hips"][1]
        for lado, (z, y, inclina) in pes.items():
            de = mais(quadril, gira(bacia, self.local[f"thigh.{lado}"][0]))
            coxa, canela = perna((de[2], de[1]), (z, y))
            inteiros = [giro(x=-coxa), giro(x=-canela), giro(x=-inclina)]
            antes = bacia
            for nome, inteiro in zip(("thigh", "shin", "foot"), inteiros):
                nome = f"{nome}.{lado}"
                self.local[nome] = (self.local[nome][0], vezes(contra(antes), inteiro))
                antes = inteiro


def bracos(balanco, cotovelo, abre=0.1, torce=0.0):
    """balanco: quanto o braço esquerdo vai à frente; o direito vai para trás o mesmo tanto."""
    fora = {}
    for lado, x in (("L", 1), ("R", -1)):
        fora[f"arm.{lado}"] = giro(x=-balanco * x + torce, z=abre * x)
        fora[f"forearm.{lado}"] = giro(x=-(cotovelo + 0.35 * max(balanco * x, 0)))
        fora[f"hand.{lado}"] = giro(x=-0.1)
    return fora


def parado(t):
    respira = math.sin(2 * math.pi * t / 3)
    peso = math.sin(2 * math.pi * t / 3 + 1)
    giros = {"spine": giro(x=0.02 + 0.012 * respira), "chest": giro(x=0.015 * respira), "neck": giro(x=0.04),
             "head": giro(x=-0.05 - 0.02 * respira, y=0.05 * peso), **bracos(0.02 * respira, 0.22, 0.09 + 0.012 * respira)}
    return Pose((0.008 * peso, QUADRIL - 0.012 + 0.004 * respira, 0), giros,
                {"L": (0.05, TORNOZELO, 0), "R": (-0.05, TORNOZELO, 0)})


def andando(passada, sobe, atraso, deita, vira, balanco, cotovelo):
    alto = quadril_de(passada, sobe, atraso)

    def pose(t):
        fase = t / passada.dura
        # O pé esquerdo está mais à frente quando toca o chão, na fase 0.
        lado = math.cos(2 * math.pi * fase)
        apoia = math.sin(2 * math.pi * fase)
        giros = {"hips": giro(x=deita * 0.4, y=-vira * lado, z=0.04 * apoia),
                 "spine": giro(x=deita * 0.35, y=vira * lado, z=-0.03 * apoia),
                 "chest": giro(x=deita * 0.25, y=vira * 1.2 * lado, z=-0.02 * apoia),
                 "neck": giro(x=-deita * 0.4, y=-vira * 0.6 * lado),
                 "head": giro(x=-deita * 0.5, y=-vira * 0.6 * lado),
                 **bracos(-balanco * math.cos(2 * math.pi * fase - 0.25), cotovelo)}
        return Pose((0.018 * apoia, alto(fase), 0), giros, {"L": passada.pe(fase), "R": passada.pe(fase + 0.5)})
    return pose


def salta(t):
    """Sai do chão esticado e recolhe uma perna; a física é quem leva o corpo para cima."""
    k = suave(t / 0.28)
    giros = {"hips": giro(x=mistura(0.05, 0.12, k)), "spine": giro(x=mistura(-0.08, 0.1, k)),
             "chest": giro(x=mistura(-0.1, 0.02, k)), "head": giro(x=mistura(-0.2, -0.12, k)),
             "arm.L": giro(x=mistura(-0.4, -0.9, k), z=mistura(0.15, 0.5, k)), "forearm.L": giro(x=-0.7),
             "arm.R": giro(x=mistura(-1.6, -0.2, k), z=mistura(-0.2, -0.75, k)), "forearm.R": giro(x=-0.8)}
    pes = {"L": (mistura(-0.05, 0.2, k), mistura(TORNOZELO, 0.42, k), mistura(-0.7, -0.35, k)),
           "R": (mistura(-0.12, -0.26, k), mistura(TORNOZELO + 0.02, 0.24, k), mistura(-0.8, -1.0, k))}
    return Pose((0, QUADRIL, 0), giros, pes)


def cai(t):
    onda = math.sin(2 * math.pi * t / 0.5)
    outra = math.cos(2 * math.pi * t / 0.5)
    giros = {"hips": giro(x=0.1), "spine": giro(x=0.14), "chest": giro(x=0.05, y=0.05 * onda),
             "head": giro(x=0.05),
             "arm.L": giro(x=-0.5 + 0.12 * onda, z=1.05 + 0.1 * outra), "forearm.L": giro(x=-0.6),
             "arm.R": giro(x=-0.5 - 0.12 * onda, z=-1.05 + 0.1 * outra), "forearm.R": giro(x=-0.6)}
    return Pose((0, QUADRIL, 0), giros, {"L": (0.14 + 0.03 * onda, 0.2, -0.25), "R": (-0.12 - 0.03 * onda, 0.15, -0.45)})


def pousa(t):
    baixo = curva([(0, 0.06), (0.1, 0.25), (0.45, 0.012)], t)
    k = baixo / 0.25
    giros = {"hips": giro(x=0.45 * k), "spine": giro(x=0.3 * k), "neck": giro(x=-0.3 * k), "head": giro(x=-0.35 * k),
             "arm.L": giro(x=mistura(0, 0.35, k), z=mistura(0.1, 0.55, k)), "forearm.L": giro(x=mistura(-0.22, -0.7, k)),
             "arm.R": giro(x=mistura(0, 0.35, k), z=-mistura(0.1, 0.55, k)), "forearm.R": giro(x=mistura(-0.22, -0.7, k))}
    return Pose((0, QUADRIL - baixo, -0.12 * k), giros, {"L": (0.08, TORNOZELO, 0), "R": (-0.06, TORNOZELO, 0)})


def golpe(t):
    """O braço direito arma atrás da cabeça, desce cruzando o corpo e volta."""
    arma = curva([(0, 0), (0.18, 1), (0.3, 0), (0.6, 0)], t)
    bate = curva([(0, 0), (0.18, 0), (0.3, 1), (0.38, 1), (0.6, 0)], t)
    giros = {"hips": giro(y=-0.12 * arma + 0.15 * bate), "spine": giro(x=-0.1 * arma + 0.2 * bate, y=-0.3 * arma + 0.35 * bate),
             "chest": giro(x=-0.12 * arma + 0.18 * bate, y=-0.35 * arma + 0.4 * bate),
             "head": giro(x=-0.1 * bate, y=0.55 * arma - 0.6 * bate),
             "arm.R": giro(x=-2.5 * arma - 0.95 * bate, z=-0.1 - 0.35 * arma + 0.35 * bate),
             "forearm.R": giro(x=-0.22 - 1.35 * arma - 0.05 * bate), "hand.R": giro(x=0.35 * arma - 0.3 * bate),
             "arm.L": giro(x=-0.7 * arma + 0.45 * bate, z=0.1 + 0.3 * arma + 0.25 * bate),
             "forearm.L": giro(x=-0.22 - 0.7 * arma - 0.6 * bate)}
    return Pose((0, QUADRIL - 0.012 - 0.05 * bate, 0.05 * bate), giros, {"L": (0.05, TORNOZELO, 0), "R": (-0.05, TORNOZELO, 0)})


CLIPES = {
    "idle": (parado, 3.0),
    "walk": (andando(ANDAR, 0.016, 0.32, 0.05, 0.09, 0.42, 0.25), ANDAR.dura),
    "run": (andando(CORRER, 0.035, 0.4, 0.3, 0.16, 0.85, 1.35), CORRER.dura),
    "jump": (salta, 0.4),
    "fall": (cai, 0.5),
    "land": (pousa, 0.45),
    "slash": (golpe, 0.6),
}


class Malha:
    def __init__(self):
        self.lugares, self.normais, self.ossos, self.indices = [], [], [], []

    def rolica(self, osso, a, b, ra, rb, achata=1.0, voltas=20, meia=6):
        """Uma cápsula de a até b, com um raio em cada ponta. achata encolhe a espessura, em z."""
        eixo = menos(b, a)
        longe = math.sqrt(sum(c * c for c in eixo)) or 1e-6
        alto = tuple(c / longe for c in eixo) if longe > 1e-5 else (0, 1, 0)
        lado = (1, 0, 0) if abs(alto[0]) < 0.9 else (0, 0, 1)
        frente = (alto[1] * lado[2] - alto[2] * lado[1], alto[2] * lado[0] - alto[0] * lado[2],
                  alto[0] * lado[1] - alto[1] * lado[0])
        frente_tamanho = math.sqrt(sum(c * c for c in frente))
        frente = tuple(c / frente_tamanho for c in frente)
        lado = (frente[1] * alto[2] - frente[2] * alto[1], frente[2] * alto[0] - frente[0] * alto[2],
                frente[0] * alto[1] - frente[1] * alto[0])
        aneis = [(a, ra, -math.pi / 2 + math.pi / 2 * i / meia) for i in range(meia + 1)]
        aneis += [(b, rb, math.pi / 2 * i / meia) for i in range(meia + 1)]
        primeiro = len(self.lugares)
        for centro, raio, sobe in aneis:
            for i in range(voltas + 1):
                volta = 2 * math.pi * i / voltas
                n = [math.cos(sobe) * (math.cos(volta) * lado[k] + math.sin(volta) * frente[k]) + math.sin(sobe) * alto[k]
                     for k in range(3)]
                p = [n[k] * raio for k in range(3)]
                p[2] *= achata
                n[2] /= achata
                tamanho = math.sqrt(sum(c * c for c in n))
                self.lugares.append(tuple(centro[k] + p[k] for k in range(3)))
                self.normais.append(tuple(c / tamanho for c in n))
                self.ossos.append(NOMES.index(osso))
        for anel in range(len(aneis) - 1):
            for i in range(voltas):
                p = primeiro + anel * (voltas + 1) + i
                q = p + voltas + 1
                self.indices += [p, p + 1, q, p + 1, q + 1, q]


def corpo():
    claro, escuro, vivo = Malha(), Malha(), Malha()
    claro.rolica("hips", (-0.06, 0.93, 0), (0.06, 0.93, 0), 0.105, 0.105, 0.85)
    escuro.rolica("spine", (0, 1.03, 0), (0, 1.12, 0), 0.095, 0.1, 0.8)
    claro.rolica("chest", (0, 1.2, 0), (0, 1.33, 0.005), 0.135, 0.165, 0.68)
    vivo.rolica("chest", (-0.045, 1.33, 0.085), (0.045, 1.33, 0.085), 0.03, 0.03, 0.9)
    escuro.rolica("neck", (0, 1.45, 0), (0, 1.55, 0), 0.05, 0.048)
    claro.rolica("head", (0, 1.63, 0.01), (0, 1.7, 0.01), 0.1, 0.108, 1.08)
    vivo.rolica("head", (-0.045, 1.665, 0.085), (0.045, 1.665, 0.085), 0.037, 0.037, 1.0)
    for lado, x in (("L", 1), ("R", -1)):
        def em(nome):
            return OSSOS[f"{nome}.{lado}"][1]
        escuro.rolica(f"arm.{lado}", em("arm"), em("arm"), 0.062, 0.062)
        claro.rolica(f"arm.{lado}", mais(em("arm"), (0.006 * x, -0.07, 0)), mais(em("forearm"), (0, 0.06, 0)), 0.052, 0.044)
        escuro.rolica(f"forearm.{lado}", em("forearm"), em("forearm"), 0.045, 0.045)
        claro.rolica(f"forearm.{lado}", mais(em("forearm"), (0, -0.055, 0)), mais(em("hand"), (0, 0.05, 0)), 0.045, 0.034)
        escuro.rolica(f"hand.{lado}", mais(em("hand"), (0, 0, 0)), mais(em("hand"), (0, -0.075, 0.01)), 0.034, 0.038, 1.15)
        escuro.rolica(f"thigh.{lado}", em("thigh"), em("thigh"), 0.08, 0.08)
        claro.rolica(f"thigh.{lado}", mais(em("thigh"), (0, -0.075, 0)), mais(em("shin"), (0, 0.075, 0)), 0.078, 0.06)
        escuro.rolica(f"shin.{lado}", em("shin"), em("shin"), 0.06, 0.06)
        claro.rolica(f"shin.{lado}", mais(em("shin"), (0, -0.075, 0)), mais(em("foot"), (0, 0.07, 0)), 0.058, 0.042)
        escuro.rolica(f"foot.{lado}", em("foot"), em("foot"), 0.045, 0.045)
        # A sola fica exatamente no chão.
        claro.rolica(f"foot.{lado}", mais(em("foot"), (0, 0.04 - TORNOZELO, -0.025)),
                     mais(em("foot"), (0, 0.035 - TORNOZELO, 0.135)), 0.04, 0.035)
    return [(claro, (0.78, 0.76, 0.7), 0.55), (escuro, (0.07, 0.08, 0.1), 0.45), (vivo, (0.95, 0.3, 0.06), 0.4)]


def grava(caminho):
    bin_, vistas, acessos = bytearray(), [], []

    def dados(valores, formato, tipo, componente, limites=False):
        while len(bin_) % 4:
            bin_.append(0)
        planos = [n for v in valores for n in (v if isinstance(v, tuple) else (v,))]
        corpo_ = struct.pack(f"<{len(planos)}{formato}", *planos)
        vistas.append({"buffer": 0, "byteOffset": len(bin_), "byteLength": len(corpo_)})
        bin_.extend(corpo_)
        acesso = {"bufferView": len(vistas) - 1, "componentType": componente, "count": len(valores), "type": tipo}
        if limites:
            colunas = list(zip(*(v if isinstance(v, tuple) else (v,) for v in valores)))
            acesso |= {"min": [min(c) for c in colunas], "max": [max(c) for c in colunas]}
        acessos.append(acesso)
        return len(acessos) - 1

    pecas, materiais = [], []
    for malha, cor, fosco in corpo():
        peca = {"attributes": {
            "POSITION": dados(malha.lugares, "f", "VEC3", 5126, True), "NORMAL": dados(malha.normais, "f", "VEC3", 5126),
            "JOINTS_0": dados([(osso, 0, 0, 0) for osso in malha.ossos], "B", "VEC4", 5121),
            "WEIGHTS_0": dados([(1.0, 0.0, 0.0, 0.0) for _ in malha.ossos], "f", "VEC4", 5126)},
            "indices": dados(malha.indices, "I", "SCALAR", 5125), "material": len(materiais)}
        pecas.append(peca)
        materiais.append({"pbrMetallicRoughness": {"baseColorFactor": [*cor, 1], "metallicFactor": 0, "roughnessFactor": fosco}})
    volta = dados([(1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, *(-c for c in OSSOS[n][1]), 1.0) for n in NOMES],
                  "f", "MAT4", 5126)
    animacoes = []
    for nome, (pose, dura) in CLIPES.items():
        quadros = round(dura * 60)
        poses = [pose(i / 60) for i in range(quadros + 1)]
        tempo = dados([i / 60 for i in range(quadros + 1)], "f", "SCALAR", 5126, True)
        canais, fontes = [], []
        for i, osso in enumerate(NOMES[1:], 1):
            fontes.append({"input": tempo, "output": dados([p.local[osso][1] for p in poses], "f", "VEC4", 5126)})
            canais.append({"sampler": len(fontes) - 1, "target": {"node": i, "path": "rotation"}})
        fontes.append({"input": tempo, "output": dados([tuple(map(float, p.local["hips"][0])) for p in poses], "f", "VEC3", 5126)})
        canais.append({"sampler": len(fontes) - 1, "target": {"node": 1, "path": "translation"}})
        animacoes.append({"name": nome, "channels": canais, "samplers": fontes})
    extras = {"foot.L": {"planted": True}, "foot.R": {"planted": True}, "neck": {"gaze": 0.4}, "head": {"gaze": 0.6}}
    nos = []
    for nome, (pai, lugar) in OSSOS.items():
        no = {"name": nome, "translation": list(menos(lugar, OSSOS[pai][1]) if pai else lugar)}
        filhos = [NOMES.index(n) for n, (p, _) in OSSOS.items() if p == nome]
        if filhos:
            no["children"] = filhos
        if nome in extras:
            no["extras"] = extras[nome]
        nos.append(no)
    nos.append({"name": "body", "mesh": 0, "skin": 0})
    while len(bin_) % 4:
        bin_.append(0)
    arquivo = {"asset": {"version": "2.0", "generator": "Adam tests/ferramentas/boneco.py"}, "scene": 0,
               "scenes": [{"nodes": [0, len(nos) - 1]}], "nodes": nos, "meshes": [{"primitives": pecas}],
               "materials": materiais, "skins": [{"joints": list(range(len(NOMES))), "skeleton": 0, "inverseBindMatrices": volta}],
               "animations": animacoes, "accessors": acessos, "bufferViews": vistas, "buffers": [{"byteLength": len(bin_)}]}
    texto = json.dumps(arquivo, separators=(",", ":")).encode()
    texto += b" " * (-len(texto) % 4)
    caminho.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(texto) + len(bin_)) +
                        struct.pack("<II", len(texto), 0x4E4F534A) + texto + struct.pack("<II", len(bin_), 0x004E4942) + bytes(bin_))


if __name__ == "__main__":
    grava(Path(__file__).resolve().parents[1] / "jogos/patio/boneco.glb")
