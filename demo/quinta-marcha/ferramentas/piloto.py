#!/usr/bin/env python3
"""Piloto automático: joga um campeonato sem janela e grava a fita das teclas.

Uso: python3 ferramentas/piloto.py <adam> <jogo> <fita.jsonl> [--etapas N] [--carro N] [--fotos pasta]
Ele só enxerga o que um jogador vê (posição na pista, velocidade, tanque, rivais) e decide a cada 4 quadros.
"""
import argparse, json, os, subprocess

a = argparse.ArgumentParser()
a.add_argument("adam"); a.add_argument("jogo"); a.add_argument("fita")
a.add_argument("--etapas", type=int, default=1); a.add_argument("--carro", type=int, default=1)
a.add_argument("--fotos"); a.add_argument("--etapa-inicial", type=int, default=1)
a.add_argument("--folga", type=float, default=0, help="chance de demorar a reagir, de 0 a 1")
o = a.parse_args()
p = subprocess.Popen([o.adam, o.jogo, "--agent"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
fita = open(o.fita, "w")
if o.fotos: os.makedirs(o.fotos, exist_ok=True)

def pede(d):
    p.stdin.write(json.dumps(d) + "\n"); p.stdin.flush()
    r = json.loads(p.stdout.readline())
    if "error" in r: raise SystemExit(r["error"])
    return r

def anda(n, **teclas):
    fita.write(json.dumps({"steps": n, "input": teclas}) + "\n")
    return pede({"steps": n, "input": teclas})

def foto(nome):
    if o.fotos: pede({"shot": f"{o.fotos}/{nome}.png"})

def toque(tecla, espera=30):
    anda(2, **{tecla: True}); return anda(espera)

s = anda(40); foto("titulo")
s = toque("start")
for _ in range(o.carro - 1): s = toque("right", 10)
foto("carro"); s = toque("start", 50)
desvio, tentativas = 0, 0
while True:
    assert s["fase"] == "pista", s["fase"]
    etapa = s["pista"]; foto(f"pista{etapa}")
    s = toque("start", 150); foto(f"largada{etapa}")
    q = 0; fotos = 0
    while s["fase"] in ("largada", "corrida"):
        c, r = s["carros"][0], s["corrida"]
        volta = r["total"] / 3
        gasto = {1: 1, 2: 1.22, 3: .78, 4: 1.08}[c["modelo"]]
        falta = (r["total"] - c["z"]) / volta * 40 * gasto
        v = c["z"] % volta
        alvo = desvio
        frente = [x for x in s["carros"][1:] if 0 < x["z"] - c["z"] < 45 and abs(x["u"] - c["u"]) < .6 and x["v"] < c["v"] + 3]
        if frente:
            x = min(frente, key=lambda x: x["z"])
            desvio = x["u"] - .75 if x["u"] > 0 else x["u"] + .75
            alvo = desvio
        elif q % 40 == 0: desvio = 0
        no_box = c["z"] > 0 and c["comb"] < falta + 2 and (v < 300 or v > volta - 60) and c["comb"] < 65
        if no_box: alvo = 1.5
        t = {"up": True}
        prev = c["u"] + c["dir"] * .12
        if prev < alvo - .05: t["right"] = True
        elif prev > alvo + .05: t["left"] = True
        if abs(c["u"]) > .85 and not no_box and c["v"] > 62: del t["up"]
        if abs(c["u"]) > 1.0 and not no_box and c["v"] > 55: t["down"] = True
        if no_box and c["v"] > 50 and v < 300: t = {**t, "down": True}; t.pop("up", None)
        if q % 90 == 0 and q > 300 and c["nitros"] and abs(c["u"]) < .4 and not frente and c["v"] > 60: t["action"] = True
        s = anda(4, **t); q += 1
        if q % 220 == 100: fotos += 1; foto(f"corrida{etapa}_{fotos}")
        if c.get("nitro") and not globals().get("fotonitro"): fotonitro = 1; foto("nitro")
        if 45 < v < 320 and c["u"] > 1.2 and not globals().get("fotobox"): fotobox = 1; foto("box")
    print(f"etapa {etapa}: {r['lugar'] if 'lugar' in r else s['corrida'].get('lugar')}º em {s['corrida']['t']/60:.1f}s, melhor volta {s['corrida'].get('melhor',0)/60:.2f}s, tanque {s['carros'][0]['comb']:.0f}, nitros {s['carros'][0]['nitros']}")
    s = anda(60); foto(f"chegada{etapa}"); s = anda(300)
    foto(f"resultado{etapa}")
    passou = s["corrida"]["passou"]
    print("   ", [(l["nome"], round(l["fim"] / 60, 1)) for l in s["corrida"]["ordem"]][:12])
    tentativas += 1
    if tentativas >= 6: break
    s = toque("start", 60)
    if passou:
        foto(f"tabela{etapa}")
        if etapa >= o.etapas or etapa == 4:
            if etapa == 4: s = toque("start", 200); foto("campeao")
            break
        s = toque("start", 60)
print("fim:", s["fase"], "quadro", s["frame"])
