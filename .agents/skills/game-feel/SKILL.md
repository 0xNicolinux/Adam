---
name: game-feel
description: >
  Sensação de impacto na Adam: congelar, tremer, piscar, esticar, partículas, som e vibração. Use
  quando o jogo parece sem peso ou os golpes não convencem. Tolerâncias de pulo ficam em
  platformer; câmera, em camera-systems.
---

# Sensação de jogo

Escolha **uma** ação importante e responda a ela em camadas, no mesmo quadro. Só depois passe à próxima.

| Camada | Na Adam | Pequeno → grande |
|---|---|---|
| parar | `adam.impact(s, {freeze=})` e `if adam.frozen(s) then return s end` | 2 → 8 quadros |
| tremer | `adam.impact(s, {shake=})` e `adam.shake(s)` | 2 → 10 px |
| piscar | `flash=1` na imagem | 2 → 4 quadros |
| deformar | `adam.squash(e, 0.8, 1.25)` | 10% → 30% |
| espalhar | `adam.burst` com `drag`, `fade`, `size_end` | 5 → 30 |
| soar | `adam.play(s, {"a","b","c"}, {vary=0.1})` e `adam.duck(s, "music", 0.4, 0.4)` | |
| vibrar | `adam.rumble(s, 0.3, 0.6, 0.1)` | 0.1 → 0.4 s |

## Regras

- O maior efeito é do acontecimento mais raro. Se tudo treme, nada treme.
- Aviso antes do golpe do inimigo vale mais que efeito depois: 20 a 40 quadros de `warn` em `adam.fight`.
- Leia a entrada antes do congelamento, senão o toque some: `adam.edges` vem primeiro em `step`.
- Deforme o desenho, nunca o corpo da colisão.
- O jogador desliga o tremor nas opções (`adam.shake` já respeita). Nada pode depender só dele. Evite mais de três clarões por segundo.

Confira o quadro do impacto e os seis seguintes: `tools/movie.py PASTA build/golpe.png --from N --every 1 --cols 6`.
