---
name: platformer
description: >
  Movimento e fases de plataforma na Adam, com adam.runner. Use para pulo, dash, parede, rampas,
  plataformas móveis, controle flutuando ou duro, e para medir vãos. Não cobre tremor e impacto
  (game-feel), nem salas do LDtk (level-design).
---

# Plataforma

O corpo já existe: `adam.runner` tem corrida, pulo, parede, dash, rampas, plataformas atravessáveis e móveis, com as dez tolerâncias do Celeste. Não reescreva física de pulo; ajuste a tabela.

1. Copie `templates/platformer` e leia [adam.runner](../../../docs/api.md#adam-personagem-de-plataforma).
2. Ajuste nesta ordem: `run`, `jump` (altura em blocos), `rise` (quadros até o topo), `fall`, depois acelerações.
3. Meça o pulo de verdade antes de desenhar vãos: faça o herói correr e pular numa fase plana com `--agent`, pedindo `get` de `entities.hero.x` e `y` quadro a quadro.
4. Vão obrigatório até 70% do alcance medido; 95% só em desafio opcional. Mudou a tabela? Meça de novo.

| Queixa | Mexa em |
|---|---|
| flutua | menos `rise`, mais `fall` |
| parece pesado | mais `jump`, `apex` maior |
| "eu apertei e não pulou" | `buffer` e `coyote`; nunca abaixo de 4 quadros |
| escorrega | menos `stop` |
| bate a cabeça em quina | `corner` |
| o pulo na parede joga longe demais | `wall_push` e `wall_lock` |

## Erros comuns

- Ensinar no perigo: a primeira vez de cada mecânica é num lugar em que errar custa pouco.
- Câmera que segue o pulo inteiro: suba só quando ele pousar (camera-systems).
- Colisão do tamanho do desenho: faça o corpo menor que a arte, e o espinho menor ainda.

Prova: uma fita que termina a fase e outra que usa cada tolerância, em `fitas/`.
