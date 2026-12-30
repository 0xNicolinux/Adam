# Direção de arte

A Adam não tem um estilo próprio: o visual é o do seu jogo. As cenas de `tests/jogos` existem para testar a engine e não servem de referência.

## Os três jeitos de montar a cena

| Jeito | Como |
|---|---|
| **2D** | `state.lens = 0`, sprites e mapas de blocos. Para pixel art puro, `state.pixelRows` e `state.antialias = false` |
| **2.5D** | o mesmo com modelos, ou com perspectiva fraca (`lens` de 15 a 25) e tudo em um plano |
| **3D** | `lens` de 40 a 70, modelos, terreno e céu |

Tudo pode se misturar: um sprite recebe a mesma luz e faz a mesma sombra que um modelo.

## O que a engine oferece

- Sol, até 256 lâmpadas à vista, luz que rebate, reflexos, neblina com volume, cantos que escurecem. Ligados por padrão.
- Relevo e acabamento por imagem, marcas em qualquer superfície, transparência, partículas.
- Água parada, de rio e uma onda que quebra; céu aberto com nuvens, inclusive com volume, e luz de uma foto `.hdr`.
- Cor, contraste, brilho, vinheta, desfoque de lente e exposição por cena.
- Shaders do próprio jogo: na superfície, na forma e na imagem pronta. Os de `tests/jogos/sombreados` são exemplos.
- Modelos com ossos, que andam, golpeiam, alcançam lugares e caem pela física. Sprites animados com relevo.
- Telas em RML e CSS, com transições, em qualquer proporção, e várias línguas.

Os campos estão em [campos.md](campos.md), e os limites medidos, em [imagem.md](decisoes/imagem.md#limites).

## O que ela não faz

- celular, navegador, Mac e consoles; placa integrada não é a meta: o alvo é 1080p a 60 quadros a partir da RX 6600;
- jogo em rede;
- em placa sem traçado de raios, espelho nítido do que está fora da tela;
- formatos do Spine, do DragonBones, do Tiled e do LDtk;
- texto em árabe, hindi e outras escritas que ligam letras;
- multidões: o custo de centenas de personagens com ossos não foi medido.
