---
name: router
description: >
  Indica qual skill de desenvolvimento de jogos abrir para cada assunto na Adam: jogabilidade,
  arte, interface, áudio, IA, câmera, física, gênero, desempenho ou publicação. Use ao criar,
  mudar ou revisar um jogo, ou quando não souber qual skill serve. Não é necessária para mexer
  só na engine em C++.
---

# Router da Adam

<!-- Adaptado para a Adam a partir do router de awesome-gamedev-agent-skills (Apache 2.0).
     O texto original foi substituído; veja .agents/NOTICE. -->

Abra a skill mais próxima do problema em `.agents/skills/<nome>/SKILL.md`. Abra uma segunda só se
ela resolver algo que a primeira não cobre. Uma correção pontual costuma pedir uma só ou nenhuma.

| Assunto | Skill |
|---|---|
| Jogo novo, protótipo, remake, "me surpreenda" | `adam-briefing`, sempre antes das demais |
| Desenvolver um jogo inteiro ou melhorar em rodadas | `game-loop` |
| Testar uma mecânica · participar de uma jam | `prototype-fast` · `game-jam` |
| Visual da cena · produzir arte | `game-visuals` · `create-game-assets` |
| Impacto e resposta · câmera | `game-feel` · `camera-systems` |
| HUD e menus · entrada e remapeamento | `game-ui-ux` · `input-systems` |
| Som e música | `audio-design` |
| Física e colisão · fases · geração procedural | `physics-tuning` · `level-design` · `procedural-gen` |
| IA de inimigos · árvores de comportamento e utilidade | `game-ai` · `ai-behavior-trees-utility-ai` |
| Diálogos · salvar e carregar | `dialogue-systems` · `save-systems` |
| Lentidão | `performance-optimization` |
| Documento de design · publicar | `game-docs` · `steam-publish`, `itch-publish` |
| Gênero | `platformer`, `roguelike`, `rpg`, `tower-defense`, `card-game`, `visual-novel`, `survival-crafting`, `puzzle` |

## Como aplicar na Adam

- `platformer`, `camera-systems`, `level-design`, `game-feel`, `game-visuals`, `audio-design`,
  `input-systems` e `save-systems` foram escritas para a Adam. As outras vêm de outras engines:
  aproveite a técnica e os números, e implemente com a [API da Adam](../../../docs/api.md).
- `game-loop`, `prototype-fast` e `game-jam` mandam escolher uma direção e começar. Aqui a direção
  vem do briefing.
- A Adam é só 2D e não aceita shaders próprios (os efeitos prontos estão em `game-visuals`; o palco iluminado, em docs/api.md): `shader-programming`, `fps-shooter` e trechos de 3D não se aplicam.
- Confira em [direção de arte](../../../docs/direcao-de-arte.md) o que a engine não faz antes de
  prometer um efeito.
