# Escolhas técnicas

Revisão de dezembro de 2026, feita para a reescrita 1.0.

## O que a Adam precisa

A decisão saiu destes requisitos, que não são os de um estúdio com editor:

1. Jogar e capturar **sem janela e sem GPU**, com o mesmo executável que abre a janela.
2. Repetir uma partida com resultado idêntico, em lote e mais rápido que o tempo real.
3. Ser operada por texto: arquivos pequenos, erros com arquivo e linha, nada que dependa de editor.
4. Usar bibliotecas conhecidas, bem documentadas e com licença permissiva.

## O que usamos

| Peça | Versão | Licença | Por quê |
|---|---|---|---|
| [SDL3](https://github.com/libsdl-org/SDL) | 3.4 | Zlib | janela, controle, som e um renderizador por software com a mesma API do da GPU |
| [SDL3_ttf](https://github.com/libsdl-org/SDL_ttf) + [FreeType](https://freetype.org) | 3.2 · 2.13.3 | Zlib · FTL | texto com acentos e fontes do jogo |
| [SDL3_mixer](https://github.com/libsdl-org/SDL_mixer) | 3.2 | Zlib | WAV, OGG, MP3, FLAC, e mistura em memória para testar som |
| [Lua](https://www.lua.org) | 5.4.9 | MIT | regras pequenas, em linguagem que agentes conhecem bem, e fácil de fechar |
| [Box2D](https://github.com/erincatto/box2d) | 3.2 | MIT | corpos rígidos, com resultado determinístico |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12 | MIT | cena, saves e protocolo do agente |
| [stb_image](https://github.com/nothings/stb) | 2.34 | domínio público ou MIT | PNG e JPG (embutido) |
| [earcut.hpp](https://github.com/mapbox/earcut.hpp) | 3.2.5 | [ISC](../src/third_party/earcut/LICENSE) | triangulação de polígonos (embutido) |
| [bc7enc](https://github.com/richgel999/bc7enc_rdo) | b943862 | [MIT ou domínio público](../src/third_party/bc7enc/LICENSE) | comprime as folhas do palco em BC7 (embutido, só na ferramenta `folhas`) |
| [SMAA](https://github.com/iryoku/smaa) | 2.8 | [MIT](../src/third_party/smaa/LICENSE) | antisserrilhado do palco: detecção de bordas e tabelas de área (embutido) |
| [Noto Sans](https://github.com/notofonts/latin-greek-cyrillic) | | [OFL 1.1](../src/fonts/OFL.txt) | fonte padrão (embutida) |

Versões e SHA-256 ficam em [cmake/dependencias.cmake](../cmake/dependencias.cmake). Lua, JSON e Box2D são sempre os baixados, porque uma versão diferente mudaria a simulação. Ao distribuir um executável, inclua os avisos de licença dessas bibliotecas; `tools/empacotar.py` já faz isso.

## O que ficou de fora

| Opção | Por que não |
|---|---|
| [raylib 6](https://raysan5.itch.io/raylib/devlog/1497342/raylib-60-released) | É a alternativa mais próxima e ganhou renderizador por software. Mas a plataforma sem janela é escolhida na compilação e [não tem entrada](https://github.com/raysan5/raylib/blob/master/src/platforms/rcore_memory.c): o jogo testado seria outro executável. |
| Godot 4 | Melhor escolha para quem trabalha num editor. Com `--headless` ela [não gera imagem](https://ask.godotengine.org/150510/godot-headless-not-same-godot-window-cant-render-the-backend), então capturar pede tela virtual e GPU. |
| [LÖVE](https://www.love2d.org/wiki/12.0) | Boa API em Lua, mas a última versão estável é de 2023 e ela só desenha com janela. |
| MonoGame, Bevy, Defold | Desenham só pela GPU: a captura em lote dependeria do driver de cada máquina. Bevy ainda muda a API a cada versão. |
| [Luau](https://luau.org/performance) | Mais rápido e com tipos, mas é um dialeto: exemplos de Lua 5.4 deixam de servir. Reavaliar se as regras pesarem. |
| ECS (EnTT, Flecs) | O estado precisa virar JSON a cada quadro. Uma tabela simples já faz isso. |

## Limites aceitos

- **Sem shaders do jogo.** A SDL 3.4 permite shaders no desenho 2D ([SDL_CreateGPURenderState](https://wiki.libsdl.org/SDL3/SDL_CreateGPURenderState)), só na GPU. A captura sem janela ficaria diferente do jogo, e a captura é o que o agente enxerga. A exceção é o palco, opcional: seus shaders vêm prontos, em SPIR-V, e a captura usa a mesma placa e o mesmo caminho da janela. Em troca, esses jogos exigem Vulkan e não capturam numa máquina sem placa.
- **AgX.** O mapeamento de tons do palco usa o ajuste polinomial de Benjamin Wrensch (MIT).
- **Copiar o estado custa.** A cada passo o estado passa de Lua para JSON e volta. Serve a centenas de entidades, não a dezenas de milhares.
- **Mesma plataforma.** O replay é idêntico na mesma compilação. Entre sistemas, funções como `math.sin` podem divergir no último dígito.
