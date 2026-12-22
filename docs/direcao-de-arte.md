# Direção de arte

A Adam não tem estilo da casa. Jogo novo começa pelo [briefing](../.agents/skills/adam-briefing/SKILL.md), e `tools/adam.py new` recusa criar sem ele. Os modelos de `templates/` trazem arte provisória, neutra e marcada: servem de mecânica, não de visual.

## Vícios a evitar

Jogos feitos sem direção tendem a sair iguais. Antes de aceitar uma escolha, confira se ela veio do briefing ou só da facilidade:

| Vício | Pergunta |
|---|---|
| Fundo escuro azul-arroxeado com acentos neon | a paleta saiu das referências do usuário? |
| Tema espacial, cristais, drones | o tema foi pedido? |
| Pixel art e fonte em blocos | o estilo pede, ou era o que estava à mão? |
| Caixas translúcidas nos cantos, título em MAIÚSCULAS numa faixa | que HUD e que telas este jogo pede? |
| Chão xadrez visto de cima, herói redondo com dois olhos | que composição, câmera e silhuetas combinam com a história? |
| Só gêneros de arcade | cartas, narrativa, gerência e interfaces também são jogos |

Troque formas, composição, tipografia, telas, nomes e sons; trocar só as cores não basta.

## O que a engine oferece

Detalhes na [API](api.md).

- Texto TTF/OTF com acentos, fontes do próprio jogo, medida, quebra e alinhamento; a fonte de blocos continua para quem quiser pixel.
- Imagens PNG e JPG no 2D e no HUD 3D, billboards, filtro `linear` (padrão) ou `nearest`.
- Polígonos, contornos, degradês e cantos arredondados com borda suavizada.
- 3D com luz direcional e ambiente, sombras, MSAA, texturas em caixas e planos, modelos GLB e shaders de fundo.

## O que a engine não faz

Avise o usuário antes de prometer:

- animação de modelos GLB (pose estática);
- shaders 2D, pós-processamento (granulado, vinheta, paleta) e modos de mistura;
- SVG, contorno e sombra de texto;
- outra resolução lógica que não 960 × 540 (nada de retrato);
- no 3D, materiais PBR, várias luzes, sombras em cascata e contorno tipo toon.

O inspetor (runtime 2D sem `--play`) e o editor do Studio são ferramentas: capture o jogo com `--play`.
