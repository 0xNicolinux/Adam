# Arquitetura

> **Descreve a 2.0**, que está na branch `main`. A 3.0 está sendo reescrita: veja o [plano](plano-3.0.md).

## Camadas

Cada camada só conhece as de cima.

| Pasta (alvo) | Responsabilidade | Testes |
|---|---|---|
| src/api | `adam.*` em Lua, embutida no executável | api |
| src/core (adam_core) | JSON, VM Lua fechada, física, `Game`: cena, passo, save. Não conhece janela, desenho nem som | partida, regras, fisica |
| src/media (adam_media) | imagens, fontes, formas, comandos do draw.lua, som e entrada | desenho, som, unidade |
| src/app (adam) | linha de comando, agente, fita e janela | partida, unidade, modelo_* |

`src/fonts` e `src/third_party` são de terceiros. Jogos ficam em outra pasta, fora do repositório, e a engine não depende deles. Regra de um jogo não entra em `src/`: vira Lua no jogo ou, se servir a vários, uma função em `src/api`.

## Um quadro

1. `Game::step` entrega o estado e a entrada ao `step` do jogo, lê o que voltou, valida e soma 1 em `frame`. Se algo falhar, o estado anterior continua valendo.
2. `Audio::step` toca os pedidos de `s.sounds`, que são apagados no passo seguinte.
3. `Canvas::draw` passa uma cópia do estado ao `draw`, em outra VM. Nada do desenho volta para as regras.

Na janela, `Clock` decide quantos passos cabem no tempo que passou, e um atraso longo não faz o jogo correr atrás. Sem janela, os passos rodam direto, sem esperar.

## O que mantém o replay

- Lua, JSON e Box2D têm versão fixa e compilam junto.
- A semente de hash e o pivô de `table.sort` do Lua são fixos ([lua_fixo.c](https://github.com/0xNicolinux/Adam/blob/main/src/core/lua_fixo.c)), e `pairs` tem ordem definida.
- Não há relógio, arquivo nem sorteio fora do estado.
- O mundo do Box2D é refeito a cada passo a partir do estado, então um save no meio de uma queda continua igual. O preço é não reaproveitar os contatos do quadro anterior.

## Erros

O Lua é compilado como C++: um erro vira exceção, os destrutores rodam e nenhuma função precisa de cuidado especial para falhar. `adam::fail` e `adam::check` são o caminho normal de erro, em português, com o arquivo e a linha do jogo.

## Desenho na placa

Janela e captura seguem o mesmo caminho: `Player` abre um dispositivo Vulkan e o `SDL_Renderer` sobre ele; sem janela, o destino é uma textura. `Board` (`src/media/placa.cpp`) acrescenta o que a SDL não faz, com os shaders de `src/media/tela`:

- `reduz`: imagem desenhada menor que o arquivo lê cópias já reduzidas, sem cintilar e sem puxar o vizinho da folha.
- `gauss` e `amplia`: desfoque gaussiano de `layer`, em 16 bits, com raio contínuo.
- `limita`: a luz de `light` soma em 16 bits e para em 1 só no fim.
- `entrega`: o quadro inteiro é desenhado em 10 bits e sai em 8 com um pontilhado que desfaz as faixas. Pixel art e palco vão direto para a tela.

Uma imagem girada pelo próprio `angle` ganha uma borda de um pixel que some aos poucos (`Canvas::tilted`). A de uma câmera girada não, porque abriria frestas entre ladrilhos.

## Palco

`src/media/palco` é a cena iluminada na placa (SDL_GPU, Vulkan), ligada por `screen.stage`. `Stage` recebe chão, figuras e fumaça, roda as passadas e devolve uma textura, que o `Canvas` desenha como qualquer outra. `interno.hpp` guarda o que os arquivos dividem: `recursos` (texturas e envios), `acervo` (folhas e malhas), `ruido`, `pipelines`, `quadro` (câmera e luz), `figuras`, `chao` e `passadas`. Os shaders ficam ao lado e, compilados, em `spv/`: depois de mudar um, rode `python3 tools/shaders.py`. As imagens entram em PNG ou em `.bc7`, feito por `src/folhas` e [tools/folhas.py](../tools/folhas.py). Fumaça e riscos próximos entram depois das nuvens, que são calculadas em meia resolução e ampliadas pela profundidade. Sem janela, cada captura soma 16 amostras do mesmo instante; na janela, a história entre quadros faz esse papel. Com a resolução interna abaixo de 100%, a história é guardada no tamanho da tela e o temporal recompõe o detalhe (`temporal.frag`); nos outros modos, `ajusta.frag` amplia.

## Acrescentar algo

1. Função de regras: um arquivo de `src/api`, em Lua. Só vá para C++ se medir que precisa.
2. Comando de desenho: `src/media/commands.cpp`.
3. Teste em `tests/` e uma linha em [api.md](api.md).
