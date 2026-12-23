<p align="center"><img src="docs/media/adam.png" alt="Logo da Adam: maçã desenhada em caracteres" width="220"></p>

# Adam 0.6

[Criar um jogo 2D ou 3D](docs/agentes.md) · [Modo padrão](AGENTS.md) · [API Lua](docs/api.md) · [Arquitetura](docs/arquitetura.md) · [Escolhas técnicas](docs/stack.md) · [Importação de assets](docs/galeria.md)

Engine para desenvolvimento e revisão por agentes. O núcleo C++20 executa cenas JSON e regras Lua em passos de 1/60 s. A SDL3 tenta Vulkan e escolhe outro driver disponível em caso de falha. O modo sem janela usa CPU. A simulação independe da apresentação. O draw.lua desenha texto TTF/OTF com acentos, imagens PNG e JPG e formas suavizadas. O alvo 3D opcional usa OpenGL, com primitivas texturizadas, billboards, luz, sombras, modelos GLB e shaders GLSL controlados por Lua.

## O que dá para fazer

Capturas geradas pela Adam. Os jogos não fazem parte do repositório: as imagens mostram capacidades da engine e não definem um estilo a seguir.

![Cena 3D clara com sombras, texturas, billboards e um painel com texto acentuado](docs/media/cena3d.jpg)

![Diálogo com escolhas e mesa de cartas em 2D, com texto TTF](docs/media/interface2d.jpg)

| 3D com draw.lua: primitivas e shaders | 3D em C++: física Jolt | 2D: draw.lua e sprites |
|---|---|---|
| ![Cobrinha 3D sobre um mar em shader](docs/media/coral.png) | ![Tiro em primeira pessoa numa rua ao entardecer](docs/media/fim.png) | ![Corrida em pseudo-3D na praia](docs/media/mare.png) |

## Começar um jogo

Jogo novo começa pelo [briefing](docs/agentes.md#comece-pelo-briefing) e parte de um modelo de mecânica em `templates/`. A pasta `games/` é local, ignorada pelo Git.

```sh
python3 tools/brief.py modelo build/briefing.json        # preencha com as respostas
python3 tools/adam.py new games/meu-jogo --template platformer --brief build/briefing.json
python3 tools/adam.py check games/meu-jogo --shot
build/adam --game games/meu-jogo --play                 # build/fps/studio --play ... no 3D
```

Os modelos são platformer, shooter, tactics, narrativa, cartas, torres, arena3d e dungeon3d. `python3 tools/install_assets.py` baixa os pacotes CC0 da [Kenney](https://kenney.nl) usados pelos modelos com arte.

Se `games/CMakeLists.txt` existir, o CMake da raiz inclui os jogos locais (C++ e testes). Sem essa pasta, a engine compila e testa da mesma forma.

## Compilar

No Linux, instale CMake 3.22+, compilador C++20, SDL3 3.4+, SDL3_ttf 3.2+, Lua 5.4+, JsonCpp, spdlog e Python 3. Execute a partir da raiz.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure

# 3D (studio): requer OpenGL; o CMake baixa GLM e Jolt
cmake -S . -B build/fps -DADAM_3D=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/fps
ctest --test-dir build/fps --output-on-failure
```

`-DADAM_BOX2D=ON` acrescenta corpos dinâmicos 2D. No Windows com Visual Studio 2022, Python e vcpkg configurado em VCPKG_ROOT, use PowerShell. Este caminho ainda precisa ser validado.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Executáveis

| Comando | Uso |
|---|---|
| `build/adam --game <pasta>` | Jogo 2D. Sem --play abre o inspetor: Espaço pausa, N avança um quadro, Tab seleciona, setas ajustam, F12 captura, Esc sai |
| `build/fps/studio --play <pasta>` | Jogo 3D com draw.lua |
| `build/fps/studio <scene.json>` | Editor de cenas com modelos GLB |

## Agente e replay

`build/adam --game <pasta> --agent` (ou `studio --play <pasta> --agent`) troca uma linha JSON por vez via stdin/stdout. Cada resposta contém o estado completo após o comando.

```jsonl
{}
{"steps":1,"input":{"up":true}}
{"steps":5,"input":{"axis":-0.5},"shot":"build/frame.bmp"}
{"save":"build/ponto.json"}
{"load":"build/ponto.json","steps":60,"input":{"auto":true}}
```

No 2D também há `reload`, `profile` e as opções `--record`, `--replay`, `--trace`, `--frames`, `--auto`, `--headless` e `--shot`. Erros de script encerram o processo com código diferente de zero. O replay pressupõe a mesma cena, regras e ambiente numérico. Use `--restricted` para regras sem arquivos, processos nem laços infinitos; sem ele, Lua tem acesso às bibliotecas padrão.

## Organização

| Pasta | Conteúdo |
|---|---|
| src/ | Engine em módulos ([arquitetura](docs/arquitetura.md)) |
| templates/ | Modelos de mecânica usados por `adam.py new` |
| tests/ | Testes e fixtures mínimas |
| games/ | Jogos locais, fora do Git |
| tools/ | Criação, verificação, assets, briefing e vídeo |
| docs/ | Guias; imagens de exemplo em docs/media |
| .agents/ | Skills dos agentes |

## Desenvolvimento assistido

Comece pelo [guia dos agentes](AGENTS.md), pela [arquitetura](docs/arquitetura.md) e pelo [catálogo de referências](docs/referencias.md).

## Licença

Código próprio sob [MIT](LICENSE). As bibliotecas e os assets conservam suas licenças e créditos. Consulte as [escolhas técnicas](docs/stack.md).

## Skills e créditos

A Adam inclui [Awesome GameDev Agent Skills](https://github.com/gamedev-skills/awesome-gamedev-agent-skills), de **Abhishek Barali e colaboradores**, sob [Apache 2.0](.agents/LICENSE). Consulte o [aviso original](.agents/NOTICE). Comece pelo [router](.agents/skills/router/SKILL.md) e siga o [modo padrão](AGENTS.md).

Para interfaces, usamos o [OpenGame Game UI Database](https://opengame.io/gui), da equipe **OpenGame**, como referência visual. Configure o servidor MCP HTTP `opengame-gui` em `https://gui.opengame.io/mcp` sem chave para buscas públicas. Consulte os [termos da coleção](https://github.com/opengamehq/game-ui-database/blob/main/LICENSE.md). As imagens e os vídeos da coleção não fazem parte da distribuição da Adam.

### Medir e capturar um quadro 3D

Na raiz, com a compilação 3D pronta, use o agente para salvar um quadro e restaurá-lo em outra execução. Troque a pasta pelo seu jogo e ajuste os passos e a entrada.

```sh
export SDL_VIDEODRIVER=offscreen
echo '{"steps":60,"input":{"up":true},"profile":true,"save":"build/quadro.json"}' | build/fps/studio --play templates/arena3d --agent
echo '{"load":"build/quadro.json","shot":"build/quadro.png"}' | build/fps/studio --play templates/arena3d --agent
```

O perfil 3D aquece o desenho antes da medição e sincroniza a GPU por quadro. Cada comando informa `frame_ms`, média `mean_ms`, máximo `max_ms`, médias `simulation_ms` e `render_ms`, passos e estado. O tempo exclui espera por apresentação, áudio e gravação da captura. Para medir 60 Hz, confira quantos quadros passam de 16,67 ms. Em 2D o perfil existente mede passos da simulação. O save contém `schema`, `project` e `state`. Restaure no mesmo projeto e omita steps para capturar sem avançar.
