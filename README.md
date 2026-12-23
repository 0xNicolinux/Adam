<p align="center"><img src="docs/media/adam.png" alt="Logo da Adam: maçã desenhada em caracteres" width="220"></p>

# Adam 2.0

Engine de jogos 2D feita para agentes. Um agente cria o jogo, joga sem abrir janela, confere o resultado e entrega capturas para uma pessoa avaliar.

[Jogar](#feito-na-adam-beyond-the-horizon) · [Criar um jogo](docs/agentes.md) · [API Lua](docs/api.md) · [Arquitetura](docs/arquitetura.md) · [Escolhas técnicas](docs/stack.md) · [Plano da 2.0](docs/plano.md) · [Vir da 1.0](docs/api.md#vir-da-10)

## Feito na Adam: Beyond the Horizon

O avô era piloto e amava voar. Você reforma o avião dele e tenta ir mais longe a cada voo, por seis regiões, até o Horizonte. A história é contada em versos.

| | |
|---|---|
| ![Avião na catapulta do Vale da Queda, entre árvores de outono e um lago](docs/media/beyond-vale.jpg) | ![Voo sobre o Deserto Vermelho, com um balão e montanhas nevadas ao fundo](docs/media/beyond-deserto.jpg) |
| ![Voo noturno sobre o oceano, com o luar na água](docs/media/beyond-oceano.jpg) | ![Voo sobre o Mar de Nuvens ao pôr do sol, com pássaros](docs/media/beyond-nuvens.jpg) |
| ![Oficina, com as peças do avião numa prateleira](docs/media/beyond-oficina.jpg) | ![Caderno aberto com a foto do hangar e versos ao lado](docs/media/beyond-historia.jpg) |

Os jogos prontos ficam em [Releases](https://github.com/0xNicolinux/Adam/releases); este repositório tem só a engine.

### Windows 10 e 11

1. Baixe [Beyond-the-Horizon-Windows.zip](https://github.com/0xNicolinux/Adam/releases/latest/download/Beyond-the-Horizon-Windows.zip) (uns 740 MB).
2. Clique nele com o botão direito e escolha **Extrair Tudo**. Abrir de dentro do .zip não funciona.
3. Na pasta extraída, dê dois cliques em **Beyond the Horizon**.

Se aparecer "O Windows protegeu o computador", clique em **Mais informações** e em **Executar assim mesmo**: o aviso surge porque o programa não tem assinatura digital paga.

### Linux

1. Baixe [Beyond-the-Horizon-Linux.zip](https://github.com/0xNicolinux/Adam/releases/latest/download/Beyond-the-Horizon-Linux.zip) e extraia. Serve para Ubuntu 24.04 e sistemas mais novos.
2. Abra **Beyond the Horizon** na pasta extraída. Se não abrir, dê permissão a ele antes: `chmod +x "Beyond the Horizon"`.

O jogo precisa de uma placa de vídeo com Vulkan. Ele começa na qualidade Alta e baixa sozinho se o computador não acompanhar; em **Ajustes › Som, tela e botões › Tela e desempenho** dá para mudar a predefinição, cada ajuste gráfico, a sincronia vertical e o limite de quadros.

Em Releases também está o **Quinta Marcha**, uma corrida no estilo dos jogos de 16 bits, que roda até sem placa de vídeo.

## Os modelos

![Quatro modelos: um diálogo, uma mesa de cartas, uma defesa de torres e uma plataforma](docs/media/modelos.jpg)

*Quatro dos modelos de `templates/`, capturados sem janela. A arte deles é provisória de propósito.*

## Como funciona

- Um jogo é uma pasta: `scene.json` (estado inicial), `game.lua` (regras), `draw.lua` (desenho) e `assets/`.
- As regras avançam 60 vezes por segundo e tudo o que importa mora numa tabela `s`. Por isso qualquer partida pode ser salva, repetida e comparada quadro a quadro.
- A mesma partida, com as mesmas entradas, dá sempre o mesmo resultado. O Lua é fechado: sem arquivos, relógio ou sorteio fora do estado.
- O executável que abre a janela é o mesmo que joga sem ela. Só o palco, a cena iluminada do Beyond the Horizon, precisa de placa de vídeo.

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

Modelos: basico, platformer, chefe, shooter, tactics, narrativa, cartas e torres. Os seus jogos ficam fora deste repositório, cada um na sua pasta; `adam.py new` recusa criar dentro dele.

Na janela: Esc sai, F5 recarrega regras, desenho e arte, F6 salva, F9 volta ao save, F11 alterna a tela cheia e F12 captura.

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

Código próprio sob [MIT](LICENSE). As bibliotecas estão em [escolhas técnicas](docs/stack.md#o-que-usamos), com versão e licença.

- [Awesome GameDev Agent Skills](https://github.com/gamedev-skills/awesome-gamedev-agent-skills), de **Abhishek Barali e colaboradores**, sob [Apache 2.0](.agents/LICENSE) ([aviso](.agents/NOTICE)).
- [OpenGame Game UI Database](https://opengame.io/gui), da equipe **OpenGame**, como referência visual de interfaces, pelo catálogo público, com `tools/telas.py` ([termos](https://github.com/opengamehq/game-ui-database/blob/main/LICENSE.md)). As imagens da coleção não fazem parte da Adam.
