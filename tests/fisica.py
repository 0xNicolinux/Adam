"""adam.physics: queda, empilhamento, giro, contato e continuação a partir de um save."""

from support import adam, agent, game, write

RULES = "function step(s, input) adam.physics(s) return s end"
GROUND = {"id": "chao", "x": 0, "y": 300, "w": 600, "h": 20, "physics": "static"}


def box(name, x, y, **more):
    return {"id": name, "x": x, "y": y, "w": 32, "h": 32, "physics": "dynamic", **more}


with game({"entities": [GROUND, box("a", 120, 0)]}, RULES) as folder:
    save = folder.parent / "s.json"
    fall, rest = agent(folder, {"steps": 30, "save": str(save)}, {"steps": 150})
    a, b = fall["entities"][1], rest["entities"][1]
    assert 0 < a["y"] < 268 and a["body"]["vy"] > 0 and "contacts" not in a
    assert abs(b["y"] - 268) < 1 and abs(b["body"]["vy"]) < 2 and b["contacts"] == ["chao"], b
    assert agent(folder, {"load": str(save), "steps": 150})[0] == rest

    # pilha de cinco caixas parada por 10 s, mesmo com o mundo refeito a cada quadro
    stack = [box(f"c{n}", 200, 268 - 32 * n) for n in range(5)]
    write(folder, scene={"entities": [GROUND, *stack]})
    (state,) = agent(folder, {"steps": 600})
    for n, e in enumerate(state["entities"][1:]):
        assert abs(e["x"] - 200) < 3 and abs(e["y"] - (268 - 32 * n)) < 3, e

    # bola quica mais alto que caixa; rampa faz a caixa girar; kinematic anda sozinho
    ball = box("bola", 100, 100, physics={"shape": "circle", "bounce": 0.9})
    ramp = {"id": "rampa", "x": 350, "y": 200, "w": 160, "h": 10, "angle": 30, "physics": "static"}
    lift = {"id": "lift", "x": 0, "y": 50, "w": 40, "h": 8, "physics": "kinematic", "body": {"vx": 60}}
    write(folder, scene={"entities": [GROUND, ball, ramp, box("dado", 420, 80), lift]})
    states = agent(folder, *[{"steps": 1}] * 90)
    height = [s["entities"][1]["y"] for s in states]
    low = height.index(max(height))
    assert min(height[low:]) < 200, "a bola não quicou"
    assert abs(states[-1]["entities"][3]["angle"]) > 10
    assert abs(states[59]["entities"][4]["x"] - 60) < .1

    for change, message in [({"physics": "mole"}, "tipo desconhecido"), ({"w": 0}, "pelo menos 1 pixel"),
                            ({"physics": {"shape": "estrela"}}, "forma desconhecida"),
                            ({"physics": {"bounce": 7}}, "bounce")]:
        write(folder, scene={"entities": [{**box("a", 0, 0), **change}]})
        adam(folder, "--headless", "--frames", 1, fail=message)
