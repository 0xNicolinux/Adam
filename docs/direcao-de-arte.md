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

Detalhes na [API](api.md#desenho).

- Texto com acentos, fontes do próprio jogo, medida, quebra e alinhamento.
- Imagens PNG e JPG com recorte, giro, espelho e cor.
- Polígonos, contornos, degradês e cantos arredondados com borda suavizada.
- Mistura aditiva (luz) e multiplicativa (sombra, tinta, papel).
- Luz e escuridão, desfoque, brilho, reflexo, ondulação, vinheta, troca de paleta e camadas com profundidade.
- Malha com textura, para capas, plantas e água, e folhas de sprites do Aseprite ou do Blender.
- Palco: figuras 2D com relevo e material, iluminadas na placa, com sombra, água, nuvens e acabamento de cinema (exige Vulkan).
- Qualquer tamanho de tela, inclusive retrato e pixel art com ampliação inteira.

## O que a engine não faz

Avise o usuário antes de prometer:

- modelos 3D em jogo: o palco usa imagens, e a câmera pouco gira;
- shaders próprios: só os efeitos prontos da API e do palco;
- animação esquelética (Spine, DragonBones): anime por quadros, com `mesh` ou movendo partes com `transform`;
- SVG, contorno e sombra automáticos de texto;
- celular e navegador.
