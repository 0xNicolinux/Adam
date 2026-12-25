<p align="center"><img src="docs/media/adam.png" alt="Logo da Adam: maçã desenhada em caracteres" width="220"></p>

# Adam

> **Esta é a branch da 3.0, em reescrita.** O programa já roda as regras de um jogo, mas ainda não desenha. Para usar a Adam hoje, vá à [branch `main`](https://github.com/0xNicolinux/Adam/tree/main), com a 2.0. O que muda e em que ordem está no [plano da 3.0](docs/plano-3.0.md). O restante desta página descreve a 2.0, menos a seção Compilar.

Engine de jogos 2D feita para agentes. Um agente cria o jogo, joga sem abrir janela, confere o resultado e entrega capturas para uma pessoa avaliar.

[O que dá para fazer](#feito-na-adam-beyond-the-horizon) · [Criar um jogo](docs/agentes.md) · [API Lua](docs/api.md) · [Arquitetura](docs/arquitetura.md) · [Escolhas técnicas](docs/stack.md) · [Plano da 2.0](docs/plano.md) · [Vir da 1.0](docs/api.md#vir-da-10)

## Feito na Adam: Beyond the Horizon

O avô era piloto e amava voar. Você reforma o avião dele e tenta ir mais longe a cada voo, por seis regiões, até o Horizonte. A história é contada em versos.

| | |
|---|---|
| ![Avião na catapulta do Vale da Queda, entre árvores de outono e um lago](docs/media/beyond-vale.jpg) | ![Voo sobre o Deserto Vermelho, com um balão e montanhas nevadas ao fundo](docs/media/beyond-deserto.jpg) |
| ![Voo noturno sobre o oceano, com o luar na água](docs/media/beyond-oceano.jpg) | ![Voo sobre o Mar de Nuvens ao pôr do sol, com pássaros](docs/media/beyond-nuvens.jpg) |
| ![Oficina, com as peças do avião numa prateleira](docs/media/beyond-oficina.jpg) | ![Caderno aberto com a foto do hangar e versos ao lado](docs/media/beyond-historia.jpg) |

*Capturas do jogo rodando na Adam 2.0. A luz, as sombras, a água, as nuvens e a névoa são calculadas na hora pelo [palco](docs/api.md), a cena iluminada da engine.*

O jogo é um projeto à parte e não está neste repositório. Ele e as imagens acima têm todos os direitos reservados ao autor; a licença MIT vale para a engine.

## Os modelos

![Quatro modelos: um diálogo, uma mesa de cartas, uma defesa de torres e uma plataforma](docs/media/modelos.jpg)

*Quatro dos modelos de `templates/`, capturados sem janela. A arte deles é provisória de propósito.*

## Como funciona

- Um jogo é uma pasta: `scene.json` (estado inicial), `game.lua` (regras), `draw.lua` (desenho) e `assets/`.
- As regras avançam 60 vezes por segundo e tudo o que importa mora numa tabela `s`. Por isso qualquer partida pode ser salva, repetida e comparada quadro a quadro.
- A mesma partida, com as mesmas entradas, dá sempre o mesmo resultado. O Lua é fechado: sem arquivos, relógio ou sorteio fora do estado.
- O executável que abre a janela é o mesmo que joga sem ela. Desenhar, com ou sem janela, pede uma placa de vídeo com Vulkan; as regras rodam em qualquer máquina.

## Compilar

Precisa de CMake 3.28, Ninja, Clang 20 ou mais novo e Python 3.11. As bibliotecas são baixadas com versão e SHA-256 fixos.

```sh
bash scripts/check.sh                    # Linux: tudo o que precisa passar
cmake --preset dev && cmake --build build/dev && ctest --test-dir build/dev
```

No Windows, use o preset `windows` em um terminal do Visual Studio que tenha o Clang, como faz o [windows.yml](.github/workflows/windows.yml). Os módulos e o que cada um pode enxergar estão em [camadas.toml](camadas.toml); as dependências, em [docs/decisoes](docs/decisoes/README.md).

## Começar um jogo

```sh
python3 tools/brief.py modelo build/briefing.json      # preencha com as respostas
python3 tools/adam.py new ../adam-jogos/meu-jogo --template platformer --brief build/briefing.json
python3 tools/adam.py check ../adam-jogos/meu-jogo --shot      # joga, confere e captura
build/adam ../adam-jogos/meu-jogo                              # abre a janela
```

Modelos: basico, platformer, chefe, shooter, tactics, narrativa, cartas e torres. Os seus jogos ficam fora deste repositório, cada um na sua pasta; `adam.py new` recusa criar dentro dele.

Na janela: Esc sai, F5 recarrega regras, desenho e arte, F6 salva, F9 volta ao save, F11 alterna a tela cheia e F12 captura. Num jogo empacotado só valem Esc e F11, e uma falha mostra um aviso para quem joga e grava os detalhes em `.erro.txt`, ao lado do progresso.

Para entregar o jogo pronto a outra pessoa:

```sh
python3 tools/empacotar.py ../adam-jogos/meu-jogo   # um .zip que abre com dois cliques
```

Ele usa o executável do sistema em que você está; `--exe` aponta para outro. As licenças das bibliotecas entram no pacote. Para o pacote do Linux funcionar em outros computadores, compile num sistema mais antigo com `-DFETCHCONTENT_TRY_FIND_PACKAGE_MODE=NEVER`, que embute a SDL.

## Jogar por linha de comando

`build/adam <pasta> --agent` recebe um comando JSON por linha e responde com o estado:

```jsonl
{"steps":60,"input":{"right":true}}
{"steps":600,"until":{"phase":"won"},"shot":"build/fim.png"}
{"get":["entities.hero.x","score"]}
```

`build/adam <pasta> --headless` joga uma fita inteira de uma vez. `build/adam --help` lista as opções, e o [guia](docs/agentes.md#jogar-sem-janela) explica todas.

## Organização

| Pasta | Conteúdo |
|---|---|
| src/ | A engine, em quatro camadas ([arquitetura](docs/arquitetura.md)) |
| templates/ | Modelos de mecânica usados por `adam.py new` |
| tests/ | Testes |
| tools/ | Criar, conferir, empacotar, buscar assets, gravar vídeo |
| docs/ | Guias |
| .agents/ | Skills dos agentes |

## Licença e créditos

Código próprio sob [MIT](LICENSE). A exceção são as capturas do Beyond the Horizon, `docs/media/beyond-*.jpg`: © 2026 0xNicolinux, todos os direitos reservados. As bibliotecas estão em [escolhas técnicas](docs/stack.md#o-que-usamos), com versão e licença.

- [Awesome GameDev Agent Skills](https://github.com/gamedev-skills/awesome-gamedev-agent-skills), de **Abhishek Barali e colaboradores**, sob [Apache 2.0](.agents/LICENSE) ([aviso](.agents/NOTICE)).
- [OpenGame Game UI Database](https://opengame.io/gui), da equipe **OpenGame**, como referência visual de interfaces, pelo catálogo público, com `tools/telas.py` ([termos](https://github.com/opengamehq/game-ui-database/blob/main/LICENSE.md)). As imagens da coleção não fazem parte da Adam.
