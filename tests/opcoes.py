"""Menu de opções usado só com controle, troca de botões, vagas de save e ícones."""

from support import adam, agent, game, picture, write

RULES = """
local o = {actions={{id="action", name="Pular"}, {id="boost", name="Correr"}}}
function step(s, input)
  local tap = adam.edges(s, input)
  if s.options then adam.options(s, tap, input, o) return s end
  if tap.pause then s.options = {} end
  if tap.start then adam.save(s, 1, {lugar="Ponte"}) end
  if tap.mode then s.vazio = adam.load(s, 2) s.cheio = adam.load(s, 1) end
  s.n = (s.n or 0) + 1
  return s
end"""
DRAW = """local o = {actions={{id="action", name="Pular"}, {id="boost", name="Correr"}}}
function draw(s) box(0,0,960,540,0x203040) adam.draw_options(s, o) end"""

with game(rules=RULES, draw=DRAW) as folder:
    pad = lambda **keys: [{"steps": 1, "input": {**keys, "device": "xbox"}}, {"steps": 1, "input": {"device": "xbox"}}]
    play = lambda *taps, **more: agent(folder, *[line for tap in taps for line in tap], **more)[-1]
    down, right, left = pad(down=True), pad(right=True), pad(left=True)
    ok, back, opened = pad(action=True), pad(secondary=True), pad(pause=True)

    s = play(opened, left, left, down, left, down, down, ok, down, ok, down, left, down, right)
    assert s["persist"]["settings"] == {"sound": .8, "volumes": {"music": .9}, "fullscreen": True, "shake": False,
                                        "vibration": False, "text": 1.15}, s["persist"]
    assert s["device"] == "xbox"

    # Controles: o botão novo de uma ação já era de outra, e as duas trocam
    to_keys = [opened] + [down] * 8 + [ok]
    s = play(*to_keys, down, ok)
    assert s["options"]["page"] == "keys" and s["options"]["wait"] == "boost"
    s = play(*to_keys, down, ok, pad(pressed="pad:a"))
    assert s["persist"]["settings"]["keys"] == {"action": ["pad:x"], "boost": ["pad:a"]}
    s = play(*to_keys, down, ok, pad(pressed="F"), back, back)
    assert s["persist"]["settings"]["keys"] == {"boost": ["F"]} and "options" not in s
    s = play(*to_keys, down, ok, pad(pressed="F"), down, ok)
    assert "keys" not in s["persist"]["settings"], "voltar ao padrão"

    # Tela e desempenho: ritmo na página de tela; os gráficos só existem com o palco
    to_screen = [opened] + [down] * 7 + [ok]
    s = play(*to_screen, ok, down, left, left, down, ok, down, ok)
    assert s["persist"]["settings"] == {"vsync": False, "fps": 300, "meter": True}, s["persist"]
    assert "page" not in s["options"] and s["options"]["focus"] == "screen", "sem palco, depois da taxa vem Voltar"
    write(folder, scene={"screen": {"w": 960, "h": 540, "stage": True}})
    to_preset = to_screen + [down] * 3
    assert play(*to_preset, right, right)["persist"]["settings"]["video"] == {"preset": "baixa"}
    s = play(*to_preset, right, right, down, ok, down, right)  # sombras: de Simples para Altas
    assert s["options"]["page"] == "video" and s["persist"]["settings"]["video"] == {"preset": "baixa", "shadows": 2}
    s = play(*to_preset, right, right, down, ok, down, right, back, pad(up=True), right)
    assert s["persist"]["settings"]["video"] == {"preset": "baixa"}, "a predefinição desfaz os ajustes à mão"
    write(folder, scene={})

    # Vagas: na memória, dentro do --save e no disco
    idle = [{"steps": 5}]
    s = play(pad(start=True), idle, pad(mode=True))
    assert s["n"] == 2 and "vazio" not in s and s["persist"]["slots"] == {"1": {"lugar": "Ponte"}}
    file, save = folder / "p.json", folder / "meio.json"
    play(pad(start=True), [{"steps": 5, "save": str(save)}])
    assert play([{"load": str(save)}], pad(mode=True))["n"] == 2
    keep = ("--persist", file)
    play(pad(start=True), idle, options=keep)
    assert (folder / "p-1.json").exists() and play(pad(mode=True), options=keep)["n"] == 2
    play(pad(start=True), options=keep)
    (folder / "p-1.json").write_text("{")
    assert play(pad(mode=True), options=keep)["n"] == 2, "volta da cópia de segurança"

    # O tamanho do texto vale para o jogo inteiro
    write(folder, draw='function draw(s) assert(measure("oi", 20) > 0) s2 = measure("oi", 20) text(0, 0, "■", 0xffffff, 40) end')
    small = picture(folder)
    write(folder, scene={"persist": {"settings": {"text": 1.3}}})
    big = picture(folder)
    size = lambda p: sum(p(x, 30)[0] > 128 for x in range(80))
    assert size(big) > size(small) * 1.2

    # Ícones em todos os aparelhos
    write(folder, scene={"screen": {"w": 480, "h": 270}}, draw="""function draw(s)
      box(0,0,480,270,0x304050)
      for row, d in ipairs({"", "xbox", "playstation", "switch", "deck"}) do
        s.device = d ~= "" and d or nil
        local x = 40
        for _, a in ipairs({"action","secondary","boost","mode","prev","zr","start","left"}) do
          if d ~= "" or (a ~= "prev" and a ~= "zr") then x = x + adam.icon(s, a, x, row*48-20, 32) + 14 end
        end
      end
    end""")
    p = picture(folder)
    assert p(40, 28) != (48, 64, 80) and p(40, 76) != (48, 64, 80)
    write(folder, rules='function step(s) adam.save(s, "../x") return s end')
    adam(folder, "--headless", "--frames", 1, fail="nome curto")
