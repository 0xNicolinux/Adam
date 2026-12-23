---
name: level-design
description: >
  Fases na Adam: ritmo, ensino, chaves e habilidades, salas do LDtk, portas, pontos de retorno e
  mapa. Use ao planejar ou revisar uma fase, ou quando o jogador se perde ou fica preso. Não
  cobre geração automática (procedural-gen) nem ajuste do pulo (platformer).
---

# Fases

Mapa pequeno: linhas de texto em scene.json com `adam.solids`. Várias salas: [LDtk com adam.world](../../../docs/api.md#adam-fases-do-ldtk).

1. **Meça** o alcance real do personagem (platformer).
2. **Rascunhe em cinza**, sem arte, e jogue. Arte antes disso vira retrabalho.
3. **Liste as salas** com o que cada saída exige e o que cada sala dá.
4. **Ritmo:** tensão sobe em dentes de serra. Descanso e ponto de retorno antes do clímax.
5. **Ensine** cada mecânica em quatro tempos: apresenta sem risco, desenvolve, combina com outra, testa.
6. **Guie** com luz (`glow`), contraste e um marco visível de longe, não com paredes.

## Não prender o jogador

Para cada descida sem volta e cada porta trancada, pergunte: com o que ele pode ter aqui, chega ao fim ou a um ponto de retorno? Contar só "todas as salas ligadas" não basta, porque a chave pode estar atrás da própria porta. Grave uma fita pela rota mínima e outra que entra em cada sala opcional e volta.

## No LDtk

- IntGrid com `solid`, `oneway`, `slope_up`, `slope_down`; o resto (`espinho`, `agua`) chega em `room.zones`.
- Portas: entidade com campo EntityRef `target` nos dois lados.
- Salas vizinhas encostadas: a passagem acontece quando o centro do herói cruza a borda.
- `adam.rest` no ponto de retorno; `adam.back(s.place, true)` para perigo que só devolve à entrada da sala.
- `s.place.lost` verdadeiro significa buraco sem sala embaixo: trate como queda.
