<p align="center"><img src="docs/media/adam.png" alt="Logo da Adam: maçã desenhada em caracteres" width="220"></p>

# Adam 2.0

Engine de jogos 2D feita para agentes. Um agente cria o jogo, joga sem abrir janela, confere o resultado e entrega capturas para uma pessoa avaliar.

[Jogar a demo](#jogue-a-demo) · [Criar um jogo](docs/agentes.md) · [API Lua](docs/api.md) · [Arquitetura](docs/arquitetura.md) · [Escolhas técnicas](docs/stack.md) · [Plano da 2.0](docs/plano.md) · [Vir da 1.0](docs/api.md#vir-da-10)

## Jogue a demo

**Quinta Marcha** é uma corrida no estilo dos jogos de 16 bits, feita inteira na Adam: quatro pistas, quatro carros, onze rivais, nitro, combustível e parada no box.

| | |
|---|---|
| ![Curva do Vale dos Pinheiros, de dia, com rivais à frente](docs/media/demo-sol.png) | ![Disputa na Serra do Poente, ao pôr do sol](docs/media/demo-poente.png) |
| ![Pelotão na chuva do Passo da Garoa](docs/media/demo-chuva.png) | ![Avenida Neon à noite, com prédios e letreiros acesos](docs/media/demo-noite.png) |
| ![Garagem com um carro na plataforma e barras de atributos](docs/media/demo-garagem.png) | ![Pódio com os três primeiros do campeonato](docs/media/demo-podio.png) |

### Windows 10 e 11

1. Baixe [Quinta-Marcha-Windows.zip](https://github.com/0xNicolinux/Adam/releases/latest/download/Quinta-Marcha-Windows.zip).
2. Clique nele com o botão direito e escolha **Extrair Tudo**.
3. Na pasta extraída, dê dois cliques em **Quinta Marcha**.

Se aparecer "O Windows protegeu o computador", clique em **Mais informações** e em **Executar assim mesmo**: o aviso surge porque o programa não tem assinatura digital paga.

<details>
<summary>Prefere compilar no Windows? Copie e cole estes comandos</summary>

1. Clique com o botão direito no menu Iniciar, abra o **Terminal** (ou PowerShell) e instale as ferramentas. Aceite os pedidos de permissão:

   ```powershell
   winget install --id Git.Git -e
   winget install --id Kitware.CMake -e
   winget install --id Python.Python.3.12 -e
   winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
   ```

2. **Feche o Terminal e abra outro**, para ele achar o que foi instalado. Depois:

   ```powershell
   git clone --depth 1 https://github.com/0xNicolinux/Adam.git
   cd Adam
   cmake -S . -B build
   cmake --build build --config Release --parallel
   .\build\Release\adam.exe demo\quinta-marcha
   ```

</details>

### Linux

Copie e cole os comandos do seu sistema. A primeira vez baixa e compila tudo, e pode levar alguns minutos.

1. Instale as ferramentas. No **Ubuntu 24.04, Mint 22** e parecidos:

   ```sh
   sudo apt update && sudo apt install -y git cmake g++ python3 pkg-config libasound2-dev libpulse-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libegl-dev libgles-dev libdrm-dev libgbm-dev libdbus-1-dev libudev-dev
   ```

   No **Arch, CachyOS, Manjaro** e parecidos:

   ```sh
   sudo pacman -S --needed base-devel git cmake python sdl3 sdl3_ttf sdl3_mixer
   ```

2. Baixe, compile e jogue:

   ```sh
   git clone --depth 1 https://github.com/0xNicolinux/Adam.git
   cd Adam
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build --parallel
   build/adam demo/quinta-marcha
   ```

Para jogar de novo, abra o terminal na pasta `Adam` e repita só a última linha.

### Teclas

| Tecla | Ação |
|---|---|
| ← → | dirige |
| ↑ ↓ | acelera e freia |
| Espaço ou Shift | nitro, três por corrida |
| Enter · E | confirma · volta |
| P | pausa |
| F11 · Esc | tela cheia · sai |

Chegue entre os cinco primeiros para avançar. Se o tanque não durar, entre no box, à direita, logo depois da largada. Toda a arte, as músicas e os sons são CC0 ([créditos](demo/quinta-marcha/assets/CREDITOS.md)).

## Os modelos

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

Modelos: basico, platformer, chefe, shooter, tactics, narrativa, cartas e torres. Os seus jogos ficam fora deste repositório, cada um na sua pasta; `adam.py new` recusa criar dentro dele. A única exceção é a demo.

Na janela: Esc sai, F5 recarrega regras, desenho e arte, F6 salva, F9 volta ao save, F11 alterna a tela cheia e F12 captura.

Para entregar o jogo pronto a outra pessoa:

```sh
python3 tools/empacotar.py ../adam-jogos/meu-jogo   # um .zip que abre com dois cliques
```

Ele usa o executável do sistema em que você está. As licenças das bibliotecas entram no pacote.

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
| demo/ | [Quinta Marcha](demo/quinta-marcha/README.md), a vitrine da engine |
| templates/ | Modelos de mecânica usados por `adam.py new` |
| tests/ | Testes |
| tools/ | Criar, conferir, empacotar, buscar assets, gravar vídeo |
| docs/ | Guias |
| .agents/ | Skills dos agentes |

## Licença e créditos

Código próprio sob [MIT](LICENSE). As bibliotecas estão em [escolhas técnicas](docs/stack.md#o-que-usamos), com versão e licença.

- [Awesome GameDev Agent Skills](https://github.com/gamedev-skills/awesome-gamedev-agent-skills), de **Abhishek Barali e colaboradores**, sob [Apache 2.0](.agents/LICENSE) ([aviso](.agents/NOTICE)).
- [OpenGame Game UI Database](https://opengame.io/gui), da equipe **OpenGame**, como referência visual de interfaces, pelo servidor MCP `https://gui.opengame.io/mcp` ([termos](https://github.com/opengamehq/game-ui-database/blob/main/LICENSE.md)). As imagens da coleção não fazem parte da Adam.
