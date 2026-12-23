<p align="center"><img src="docs/media/adam.png" alt="Logo da Adam: maçã desenhada em caracteres" width="220"></p>

# Adam 1.0

Engine de jogos 2D feita para agentes. Um agente cria o jogo, joga sem abrir janela, confere o resultado e entrega capturas para uma pessoa avaliar.

[Criar um jogo](docs/agentes.md) · [API Lua](docs/api.md) · [Arquitetura](docs/arquitetura.md) · [Escolhas técnicas](docs/stack.md) · [Vir da 0.6](docs/api.md#vir-da-06)

![Quatro modelos: um diálogo, uma mesa de cartas, uma defesa de torres e uma plataforma](docs/media/modelos.jpg)

*Quatro dos modelos de `templates/`, capturados sem janela. A arte deles é provisória de propósito.*

## Como funciona

- Um jogo é uma pasta: `scene.json` (estado inicial), `game.lua` (regras), `draw.lua` (desenho) e `assets/`.
- As regras avançam 60 vezes por segundo e tudo o que importa mora numa tabela `s`. Por isso qualquer partida pode ser salva, repetida e comparada quadro a quadro.
- A mesma partida, com as mesmas entradas, dá sempre o mesmo resultado. O Lua é fechado: sem arquivos, relógio ou sorteio fora do estado.
- O executável que abre a janela é o mesmo que joga sem ela, só com CPU.

## Compilar

Precisa de CMake 3.24, um compilador C++20 e Python 3. As bibliotecas são baixadas com versão e SHA-256 fixos. Se o sistema já tiver SDL3 3.4, SDL3_ttf e SDL3_mixer 3.2, elas são usadas.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Num Linux sem SDL3, instale antes os pacotes de desenvolvimento listados em [linux.yml](.github/workflows/linux.yml), senão a SDL compila sem janela ou sem som. No Windows os comandos são os mesmos; com Visual Studio, acrescente `--config Release` ao segundo e `-C Release` ao terceiro.

## Começar um jogo

```sh
python3 tools/brief.py modelo build/briefing.json      # preencha com as respostas
python3 tools/adam.py new ../adam-jogos/meu-jogo --template platformer --brief build/briefing.json
python3 tools/adam.py check ../adam-jogos/meu-jogo --shot      # joga, confere e captura
build/adam ../adam-jogos/meu-jogo                              # abre a janela
```

Modelos: basico, platformer, shooter, tactics, narrativa, cartas e torres. Os jogos ficam fora deste repositório, cada um na sua pasta; `adam.py new` recusa criar dentro dele.

Na janela: Esc sai, F5 recarrega regras, desenho e arte, F6 salva, F9 volta ao save, F11 alterna a tela cheia e F12 captura.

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
| tools/ | Criar, conferir, buscar assets, gravar vídeo |
| docs/ | Guias |
| .agents/ | Skills dos agentes |

## Licença e créditos

Código próprio sob [MIT](LICENSE). As bibliotecas estão em [escolhas técnicas](docs/stack.md#o-que-usamos), com versão e licença.

- [Awesome GameDev Agent Skills](https://github.com/gamedev-skills/awesome-gamedev-agent-skills), de **Abhishek Barali e colaboradores**, sob [Apache 2.0](.agents/LICENSE) ([aviso](.agents/NOTICE)).
- [OpenGame Game UI Database](https://opengame.io/gui), da equipe **OpenGame**, como referência visual de interfaces, pelo servidor MCP `https://gui.opengame.io/mcp` ([termos](https://github.com/opengamehq/game-ui-database/blob/main/LICENSE.md)). As imagens da coleção não fazem parte da Adam.
