"""Agente, fita, trace, save, progresso e linha de comando."""

import json

from support import adam, agent, game, write

RULES = """
function step(s, input)
  local e = adam.find(s, "bola")
  e.x = e.x + (input.right and 4 or 0) + adam.random(s)
  if e.x > 100 then s.phase = "fim" end
  return s
end"""
SCENE = {"title": "Bola", "seed": 7, "phase": "jogo", "entities": [{"id": "bola", "x": 0}], "fila": [{"n": 1}, {"n": 2}]}

with game(SCENE, RULES) as folder:
    out = folder.parent
    # fita gravada, repetida e rastreada dá a mesma partida
    tape, trace = out / "fita.jsonl", out / "trace.jsonl"
    a, b = agent(folder, {"steps": 5, "input": {"right": True}}, {"steps": 40}, options=("--record", tape))
    assert (a["frame"], b["frame"]) == (5, 45) and a["entities"][0]["x"] > 20
    (final,) = adam(folder, "--headless", "--replay", tape, "--trace", trace)
    rows = [json.loads(line) for line in trace.read_text().splitlines()]
    assert final == b and rows[-1]["state"] == b and rows[0]["input"] == {"right": True} and len(rows) == 45
    # o resumo muda exatamente nos campos que mudaram
    digest = out / "resumo.jsonl"
    adam(folder, "--headless", "--replay", tape, "--digest", digest)
    sums = [json.loads(line) for line in digest.read_text().splitlines()]
    assert len(sums) == 45 and all(s.keys() == r["state"].keys() for s, r in zip(sums, rows))
    for (a0, b0), (a1, b1) in zip(zip(sums, sums[1:]), zip(rows, rows[1:])):
        assert all((a0[k] == b0[k]) == (a1["state"][k] == b1["state"][k]) for k in b0)
    (cut,) = adam(folder, "--headless", "--replay", tape, "--frames", 5)
    assert cut == a
    assert adam(folder, "--headless")[0]["frame"] == 600

    # save, volta e recarga
    save = out / "é save.json"  # caminho com acento e espaço
    saved, later, back, again = agent(
        folder, {"steps": 30, "save": str(save)}, {"steps": 10}, {"load": str(save)}, {"steps": 10, "reload": True})
    assert back == saved and again == later
    write(folder, scene={**SCENE, "title": "Outro"})
    (refused,) = agent(folder, {"load": str(save)}, code=1)
    assert "não é um save deste jogo" in refused["error"]
    write(folder, scene=SCENE)

    # parar numa condição e pedir só alguns campos
    stop, stuck, some = agent(
        folder, {"steps": 1000, "input": {"right": True}, "until": {"phase": "fim"}},
        {"steps": 3, "until": {"phase": "nunca"}}, {"get": ["entities.bola.id", "fila.2.n", "nada.aqui"]})
    assert stop["reached"] and 15 < stop["frame"] < 30 and "entities" not in stop
    assert not stuck["reached"] and stuck["frame"] == stop["frame"] + 3
    assert some["get"] == {"entities.bola.id": "bola", "fila.2.n": 2, "nada.aqui": None}

    # um comando errado responde o erro e a sessão continua
    replies = agent(folder, {"steps": -1}, {"passos": 3}, {"steps": 1, "input": 5}, {"load": "nada"}, {"steps": 2}, code=1)
    assert ["error" in r for r in replies] == [True] * 4 + [False] and replies[-1]["frame"] == 2

    # linha de comando
    adam(fail="pasta do jogo")
    adam(folder, "--nada", fail="--nada")
    adam(folder, "--frames", "x", "--headless", fail="inteiro")
    adam(folder, "--headless", "--replay", tape, "--record", tape, fail="mesmo arquivo")
    bad = out / "ruim.jsonl"
    bad.write_text('{"steps":1}\n{"input":{}}\n')
    adam(folder, "--headless", "--replay", bad, fail="ruim.jsonl:2")

# o progresso só sobrevive quando pedido, e um arquivo quebrado não impede o jogo
with game({"title": "Recordes"}, """
function step(s, input)
  s.persist = s.persist or {}
  if s.frame == 0 then s.persist.vezes = (s.persist.vezes or 0) + 1 end
  adam.record(s, "melhor", 10)
  return s
end""") as folder:
    save = folder.parent / "nova" / "progresso.json"
    keep = ("--persist", save)
    for times in (1, 2):
        assert agent(folder, {"steps": 1}, options=keep)[0]["persist"] == {"vezes": times, "melhor": 10}
    assert json.loads(save.read_text()) == {"vezes": 2, "melhor": 10}
    assert agent(folder, {"steps": 1})[0]["persist"]["vezes"] == 1
    save.write_text("{quebrado")
    assert agent(folder, {"steps": 1}, options=keep)[0]["persist"]["vezes"] == 2, "volta da cópia de segurança"
    save.write_text("{quebrado"), save.with_name("progresso.json.bak").write_text("")
    assert agent(folder, {"steps": 1}, options=keep)[0]["persist"]["vezes"] == 1
    assert save.with_name("progresso.json.corrompido").exists()
