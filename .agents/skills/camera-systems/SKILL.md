---
name: camera-systems
description: >
  Câmera 2D na Adam: seguir, antecipar, limitar, zoom, salas e profundidade. Use para câmera que
  treme, enjoa, mostra fora da fase ou esconde o perigo. Tempo e força do tremor ficam em game-feel.
---

# Câmera

`s.cam = {x=, y=, zoom=, w=, h=}` olha para o centro. Desenhe o mundo dentro de `camera(s.cam, fn)` e o HUD fora.

| Quero | Use |
|---|---|
| seguir sem sair da fase | `adam.follow(s.cam, x, y, 0.12, limites)` |
| antecipar | siga `x + 60*face`, não o herói; mude `face` só depois de uns 10 quadros na nova direção |
| não subir a cada pulo | guarde `s.chao = hero.y` ao pousar e siga `s.chao`; siga `hero.y` se ele cair abaixo |
| salas com passagem | `adam.visit` (level-design) |
| enquadrar herói e chefe | siga o ponto médio; `zoom` = tela ÷ (distância + margem), entre 0.7 e 1, aproximando 5% por quadro |
| fundo em camadas | `camera(s.cam, fn, 0.3)`: longe anda menos; 1.3 passa na frente |
| tremor | some `adam.shake(s)` a uma **cópia** da câmera em draw.lua, nunca em `s.cam` |

Mistura por referência: 0.08 calmo, 0.15 ação, 1 colado. Velocidade alta pede antecipação maior, não mistura maior.

## Erros comuns

- Mover a câmera em draw.lua: o save e a fita deixam de bater. Mova em `step`.
- Tela diferente de 960 × 540 sem `w` e `h` na câmera.
- Camadas de fundo sem sobra: com profundidade menor que 1 ainda aparece `largura da tela + fase × profundidade`.

Confira com `tools/movie.py PASTA build/folha.png --every 30`: o herói e o próximo perigo precisam caber em todos os quadros.
