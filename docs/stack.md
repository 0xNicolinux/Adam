# Escolhas técnicas da Adam

A API dos jogos pertence à Adam. Os jogos descrevem entidades, ações, câmera, recursos e objetivos. O agente controla a execução por comandos JSONL e recebe estado, eventos, erros e capturas. Tipos de GPU, identificadores de física e ponteiros de bibliotecas ficam no adaptador C++.

## Familiaridade para agentes

Priorizar bibliotecas amplamente usadas, com exemplos oficiais pequenos, documentação por versão e mensagens de erro pesquisáveis. Popularidade é um indicador indireto. Não sabemos quais versões fizeram parte do treinamento de cada modelo. Verificar especialmente a diferença entre SDL2 e SDL3 e entre Box2D 2.x e 3.x.

Antes de escolher um renderer, comparar [raylib](https://github.com/raysan5/raylib) e Filament. A [coleção de exemplos da raylib](https://www.raylib.com/examples.html) cobre modelos, câmeras e shaders. Ela também assume responsabilidades que a SDL já cumpre. Usar um executável isolado para o teste e evitar duas bibliotecas controlando a mesma janela.

Dar ao agente a mesma tarefa em cada opção com versões fixadas e contexto inicial equivalente. Carregar um GLB, mover a câmera, capturar um quadro e corrigir o caminho de uma textura ausente. Repetir três vezes em sessões novas. Registrar compilações até o sucesso, chamadas a APIs inexistentes, intervenções humanas e tempo total. Entre opções que passam nos requisitos de execução e replay, preferir a que os agentes usam corretamente com menos ajuda. Ainda não há medições comparativas.

## O que implementar

- **Adam** mantém o passo fixo, a ordem de comandos, os identificadores estáveis, as sementes, o formato de cena, os contratos de componentes, a gravação e o diagnóstico de divergências. Uma partida sem captura precisa funcionar sem inicializar vídeo.
- **Jogos** definem regras, comportamento, níveis, direção visual e critérios de vitória. O piloto de aceitação envia as mesmas ações disponíveis ao jogador.
- **Bibliotecas** executam renderização, resolução de colisões, navegação, decodificação e animação. Cada integração começa com um caso de jogo e um teste. Evitar uma segunda API genérica que apenas renomeie funções do fornecedor.

## Renderização

Manter SDL_Renderer no 2D, inclusive o caminho em software. Para o 3D, testar raylib e Filament em alvos opcionais. Preservar o OpenGL atual até reproduzir as cenas existentes. Usar um renderer por executável de teste.

| Candidato | O que entrega | Trabalho que fica para a Adam |
|---|---|---|
| [raylib](https://github.com/raysan5/raylib) · simplicidade | API C de alto nível para 2D e 3D, modelos, câmeras e shaders | Medir o custo de preservar SDL, entrada e captura sem janela. |
| [Filament](https://github.com/google/filament) · iluminação | Materiais PBR, iluminação, pós-processamento, gltfio e backends gráficos | Integrar janela SDL, câmera, captura, geometria procedural e materiais sem iluminação para o FPS retrô. Verificar custo de distribuição e ferramentas de materiais. |
| [bgfx](https://github.com/bkaradzic/bgfx) · alternativa para estilo próprio | Abstração de GPU e [compilação de shaders no CMake](https://github.com/bkaradzic/bgfx.cmake) | Implementar iluminação, materiais, passes e integração de malhas. Preferir se Filament impedir o estilo ou a captura exigida. |
| [SDL GPU](https://wiki.libsdl.org/SDL3/CategoryGPU) | API já disponível na SDL3 sobre Vulkan, D3D12 e Metal | Gerir pipelines, recursos, passes e formatos de shaders com SDL_shadercross. Boa opção para um renderizador pequeno e especializado. |
| [Diligent Engine](https://github.com/DiligentGraphics/DiligentEngine) | API C++ de baixo nível com vários backends e utilitários | Integrar uma segunda infraestrutura gráfica. Reavaliar se surgir uma exigência específica de backend. |

### Experimento de decisão

1. Registrar no mesmo hardware o tempo de build, tamanho distribuído, memória de pico e tempo de quadro p50/p95 do caminho atual. Separar CPU e GPU. Usar 960 × 540, 120 quadros de aquecimento e 600 medidos em três execuções.
2. Carregar a mesma cena de modelos com texturas e câmera idênticas. Testar leitura de pixels sem janela no Linux. Manter cgltf para metadados e colisão somente se necessário, evitando carregar o mesmo recurso duas vezes.
3. Reproduzir um FPS de referência com semente fixa. Comparar o trace da simulação quadro a quadro e uma captura. Conferir profundidade, recorte da arma, transparência das palmeiras, HUD e legibilidade. Diferenças visuais exigem revisão humana.
4. Exigir compilação reproduzível, simulação sem GPU, captura automatizada e replay sem divergência. Publicar medições e restrições antes de substituir o renderer. Se falhar, guardar o diagnóstico e testar bgfx com o mesmo protocolo.

## Serviços compartilhados

| Área | Escolha e limite |
|---|---|
| Plataforma e áudio | Manter SDL3 e o mixer atual. Wwise continua opcional. |
| Scripts e dados | Manter Lua, JsonCpp e spdlog. Oferecer exemplos mínimos e validação de comandos antes de ampliar a API 3D. |
| Física | Manter [Jolt](https://github.com/jrouwe/JoltPhysics) no FPS. Testar [Box2D](https://github.com/erincatto/box2d) para corpos dinâmicos 2D. Preservar os controles simples. |
| Navegação | [Recast](https://github.com/recastnavigation/recastnavigation) gera a malha e Detour consulta caminhos. As decisões dos inimigos continuam no jogo. |
| Animação | Começar com animação glTF do renderer escolhido. Usar [ozz](https://github.com/guillaumeblanc/ozz-animation) se o jogo exigir mistura de poses independente da apresentação. |
| Ferramentas | Dear ImGui para inspeção e Tracy para medições. Flecs, Taskflow e mimalloc só entram quando houver ganho demonstrado. |

## Proveniência

O [CMake da engine](../src/CMakeLists.txt) fixa GLM 1.0.1 (MIT), Jolt 5.3.0 (MIT) e, opcionalmente, Box2D 3.1.1 (MIT), com versão e SHA-256. [cgltf 1.15](../src/assets/cgltf.h) inclui a licença MIT. Os pacotes Kenney (CC0) são baixados por [tools/install_assets.py](../tools/install_assets.py) e não ficam no repositório. Conferir as licenças e coletar avisos de dependências transitivas antes de distribuir binários. Filament, bgfx e Diligent continuam candidatos, sem dependência instalada.

## Resultado das provas de renderização no Linux

**Decisão provisória.** Manter o renderer OpenGL atual. Provas anteriores com raylib e Filament 1.82.0 confirmaram carregamento de GLB e captura sem janela; o código dessas provas saiu do repositório. A raylib usa SDL2 separado da SDL3 da Adam, inverte o sentido horizontal da captura e avisou sobre índices de 32 bits convertidos em 16 bits. Faltam equivalência de câmera, comparação de desempenho e testes com agentes independentes para escolher um substituto.
