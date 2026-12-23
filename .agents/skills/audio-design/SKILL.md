---
name: audio-design
description: >
  Som e música na Adam: grupos, camadas de música, variação, eco, abafamento e volume. Use para
  misturar um jogo, música que reage à luta, passos repetitivos ou som embolado.
---

# Som

Três grupos bastam: `music`, `sfx` e, se houver, `voz` ou `ambiente`. O jogador controla cada um nas opções.

| Situação | Na Adam |
|---|---|
| música da tela | `adam.loop(s, "musica", {key="tema", from=8.5})`; `from` pula a introdução na repetição |
| música que cresce na luta | `layers={base=1, luta=0}` com arquivos do mesmo tamanho; mude os volumes, com `fade=1` |
| vento, motor, chuva | `adam.loop(s, "motor", {key="motor", group="sfx"})` e mude `volume` e `pitch` a cada passo |
| passos, golpes | `adam.play(s, {"p1","p2","p3"}, {vary=0.08, volume=0.5})` |
| impacto grande | `adam.duck(s, "music", 0.3, 0.6)` |
| pausa, debaixo d'água | `adam.mix(s, "music", {muffle=0.7})` |
| caverna, catedral | `adam.mix(s, "sfx", {echo=0.35})` |

## Volumes de partida

Música 0.4, ambiente 0.25, passos 0.3, golpes 0.7, vitória 0.9. O golpe do jogador é mais claro que o do inimigo; o aviso de perigo é mais claro que tudo.

## Conferir

`build/adam PASTA --headless --replay fita --wav build/som.wav`, depois `ffmpeg -i build/som.wav -af ebur128 -f null -`. Mire em torno de -18 LUFS no geral. A engine limita os picos, então distorção constante significa sons demais, não estouro. Se ninguém ouviu, diga isso no relato.
