# Catálogo de referências

Consulte por necessidade. As pastas locais são opcionais e ficam em `~/Projetos/referencias`. O build não depende delas.

## Produção e estudo visual

| Fonte e revisão local | Onde começar | Aplicação na Adam |
|---|---|---|
| [Claude Code Game Studios](https://github.com/Donchitos/Claude-Code-Game-Studios), abc0de7, MIT | ../referencias/claude-code-game-studios/studio-tests/README.md e .claude/docs/director-gates/cd-playtest.md dentro desse projeto | Separar teste do agente, teste do jogo e julgamento humano. O relatório de `adam.py check` mantém a revisão humana pendente. |
| [GLSL Studies](https://github.com/gokayfem/glsl-studies), eedc89b, MIT com avisos de terceiros | ../referencias/glsl-studies/README.md, credit.md e THIRD_PARTY_NOTICES.md | Estudar efeitos com capturas comparáveis. A apresentação SDL atual não carrega módulos GLSL ES diretamente. |

Para experimentar um rastro, estudar `vfx_palette/lib/05_arcane_homing_orb_trail.glsl`. Para uma descarga num evento de pontuação, estudar `vfx_animated/lib/01_charge_and_release_energy_nova.glsl`. Comparar o mesmo quadro do replay com e sem efeito, conferindo a leitura da bola e a igualdade do estado. Nenhum shader foi incorporado nesta versão.

## Bibliotecas de desenho

| Componente | Versão e licença | Onde e teste |
|---|---|---|
| [SDL_ttf](https://github.com/libsdl-org/SDL_ttf) | 3.2+, zlib; usa FreeType e HarfBuzz do sistema | src/text; tests/render2d.py e render3d.py |
| [stb_image](https://github.com/nothings/stb) | 2.34 (commit 2186693), domínio público ou MIT | src/third_party/stb; PNG e JPG em src/assets/image.cpp |
| [earcut.hpp](https://github.com/mapbox/earcut.hpp) | 3.2.5, ISC, © Mapbox ([licença](../src/third_party/earcut/LICENSE)) | src/render2d/shapes.cpp, triangulação de polygon |
| [Noto Sans](https://github.com/notofonts/latin-greek-cyrillic) Regular e Bold | SIL OFL 1.1, © 2022 The Noto Project Authors ([licença](../src/assets/fonts/OFL.txt)) | embutidas no binário como "sans" e "bold" |

## Bibliotecas

O [catálogo de raizam](https://github.com/raizam/gamedev_libraries) ajuda a localizar alternativas. Verificar sempre o projeto de origem, licença, suporte Linux e Windows, testes e custo de integração.

| Tecnologia | Decisão e momento de reavaliar |
|---|---|
| C++20 e CMake | Base atual. Considerar C++23 quando uma funcionalidade trouxer ganho verificável nos compiladores alvo. |
| [spdlog](https://github.com/gabime/spdlog) | Integrado no executável. Erros em stderr preservam stdout para JSONL. |
| SDL3, Lua e JsonCpp | Integrados para plataforma, regras e estado. SDL tenta Vulkan e permite outra escolha de driver. |
| [GLFW](https://github.com/glfw/glfw) | Manter SDL3 como única responsável por janelas e entradas. |
| [GLM](https://github.com/g-truc/glm) | GLM 1.0.1 integrado no alvo 3D para vetores, câmera e projeção. |
| [EnTT](https://github.com/skypjack/entt) | Comparar com o estado atual sob carga antes de migrar componentes. Preservar IDs e ordem de replay. |
| [Jolt Physics](https://github.com/jrouwe/JoltPhysics) | Jolt 5.3.0 integrado em src/physics/world.cpp para colisões e raios, com testes de queda, contato e replay. Colisões simples 2D permanecem em Lua. |
| [bgfx](https://github.com/bkaradzic/bgfx) e Vulkan | Avaliar um backend com shaders quando o desenho atual limitar os jogos. Medir tempo de quadro e validar captura sem janela. |
| [Dear ImGui](https://github.com/ocornut/imgui) | Candidato ao inspetor quando houver edição de múltiplos componentes e painéis. |
| [miniaudio](https://github.com/mackron/miniaudio) | Avaliar para mixagem de músicas e efeitos quando o áudio SDL atual ficar insuficiente. |
| [cgltf](https://github.com/jkuhlmann/cgltf) | Integrado em src/assets para modelos glTF estáticos. |

Ao integrar uma biblioteca, registrar a versão usada, o módulo consumidor, as atribuições, o teste de regressão e a alteração no manifesto vcpkg. Os links de avaliação não representam dependências instaladas.
