---
name: game-visuals
description: >
  Luz, clima e atmosfera 2D na Adam: noite, neon, chuva, névoa, água com reflexo, calor, brilho,
  profundidade. Use para "deixa com cara de chuva", "mais cinematográfico", "parece chapado". Para
  produzir imagens use create-game-assets.
---

# Visual

Parta do que a pessoa deve notar. Mude uma coisa visível, compare a captura, depois a próxima.

| Pedido | Técnica |
|---|---|
| noite, caverna | `light(ambiente, fn)` com um `glow` por lâmpada; ambiente colorido, nunca preto |
| neon, brilho | desenhe normal e repita as partes acesas em `layer({blur=12, blend="add", alpha=.6}, fn)` |
| chão molhado, água | `layer({mirror=y, alpha=.35, wave={size=3,length=24,time=s.frame/90}, tint=0x90b0d0}, mundo)` |
| calor, sonho | o mundo inteiro em `layer({wave=...})` com `size` 1 ou 2 |
| névoa, distância | cada camada mais longe com `flash=0.2…0.7` e `flash_color` da cor do céu |
| foco no herói | fundo em `layer({blur=3}, fundo)`; guarde o resultado parado com `backdrop` |
| chuva, neve, poeira | partículas em duas profundidades, com `camera(cam, fn, 0.6)` e `1.3` |
| capa, bandeira, planta | `mesh`, com a grade calculada por seno em draw.lua |
| hora do dia | `blend("multiply")` com uma cor por cima de tudo, e outra cor de ambiente |
| parece chapado | três planos de valor: fundo claro e pouco contraste, meio com o jogo, frente escura e desfocada |

## Ordem do quadro

fundo → camadas longe → jogo → frente → `light` → brilhos em `add` → correção de cor → `vignette` → HUD. O HUD nunca entra na luz.

## Cuidados

- O herói e o perigo se destacam do fundo em escala de cinza. Teste: `magick captura.png -colorspace Gray cinza.png`.
- Cada `layer` custa uma tela inteira na CPU das capturas: junte desenhos, até umas quatro por quadro.
- Use uma luz com motivo (lâmpada, janela, lua). Brilho em tudo é o vício mais comum.
- A captura e a janela usam as mesmas contas, então a captura vale como prova. Veja também um quadro cheio de ação, não só o parado.
