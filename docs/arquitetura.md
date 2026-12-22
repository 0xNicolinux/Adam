# Arquitetura e contratos da Adam

## Módulos

Cada pasta de src/ é uma camada. As setas de dependência apontam para cima na tabela.

| Pasta (alvo CMake) | Responsabilidade | Como verificar |
|---|---|---|
| core (adam_core) | JSON, sandbox Lua, `Game`: cena, step, validação, save. A biblioteca `adam.*` fica em core/api, um arquivo por assunto, embutida pelo CMake | tests/grid.cpp, sandbox, services, components |
| audio (adam_audio) | Mixer de WAV, sons declarados na cena e bipes sintetizados | tests/audio.cpp, canvas2d, studio |
| input e runtime (adam_runtime) | Teclado/mouse/controle, protocolo JSONL do agente, passo fixo, argumentos e atalhos comuns ao 2D e ao 3D | tests/session.py, timing.cpp |
| text, assets e render2d/toolkit (adam_draw) | Fontes TTF, decodificação de imagens, formas e os comandos comuns ao draw.lua 2D e ao HUD 3D | tests/render2d.py, render3d.py |
| render2d (adam_render2d) | Janela ou superfície, draw.lua 2D, desenho padrão e inspetor | tests/canvas2d.py, render2d.py |
| physics | Box2D 2D (opcional, dentro de adam_core) e Jolt 3D (adam_physics3d) | tests/box.py, physics3d.cpp |
| assets | Modelos glTF (cgltf) e validação de nomes de recursos | tests/studio.py |
| render3d (adam3d, adam_canvas3d) | Janela OpenGL, primitivas, texturas, luz e sombras; draw.lua 3D em um arquivo por grupo de comandos | tests/studio.py, render3d.py |
| editor (adam_editor) | Cena de modelos em hierarquia, edição com desfazer e desenho | tests/studio.py |
| apps/adam, apps/studio | Executáveis: ligam os módulos à linha de comando | session, studio |

Jogos em C++ ligam `adam3d` (desenho, modelos, áudio e física). Eles ficam em games/, fora do repositório, com o próprio CMakeLists.txt. A engine não pode depender dessa pasta.

A [API de entidades, física e recursos](api.md) descreve os componentes, o desenho opcional, o gerador de projetos e o diagnóstico por quadro.

## Funções próprias

Use `adam::Game(dir, restricted)` para carregar uma cena. `tick(input)` avança um quadro, `state()` expõe uma referência somente leitura ao estado atual e `moveEntity(index, dx, dy)` edita uma posição sem avançar o relógio. Copie o valor retornado por state para preservar um instantâneo. O índice C++ começa em zero. Lua começa em um.

Uma função compartilhada deve representar uma operação da Adam ou isolar uma dependência. Movimentação de raquete e consumo de turnos pertencem a jogos distintos. Mantenha essas regras em Lua. Evite encapsular cada chamada SDL em outra função idêntica.

## Cena e tempo

O jogo fornece scene.json e game.lua. Consulte templates/. No 2D cada entidade precisa de id, x, y, w e h; sem draw.lua, também de color RGB hexadecimal. No 3D, de id e position. A tela lógica tem 960 × 540. A ordem define a sobreposição. Um item de labels indica field, x, y, color e scale. O contrato atual exige uma lista não vazia de entidades.

A cada tick a engine zera sound, chama step(estado, entrada), recebe o novo estado e incrementa frame. O modo em janela busca 60 passos por segundo. A simulação em lote avança sem esperar. Em jogos por turnos mantenha turn separado de frame e registre no estado a última entrada. O replay lê entradas na ordem original. Reproduza com a mesma versão do jogo e o mesmo estado inicial.

## Novo gênero

1. Parta do modelo de templates/ mais próximo com `tools/adam.py new --template` (depois do briefing).
2. Escreva as regras em game.lua e descreva como vencer ou medir progresso em smoke.jsonl e expected.json.
3. Rode `tools/adam.py check <pasta> --shot`: duas partidas, comparação quadro a quadro, expectativas e captura.
4. Se o gênero exigir um serviço novo na engine, acrescente uma fixture mínima em tests/fixtures/ e um teste CTest.

## Autonomia e limites

`--restricted` expõe apenas a API adam, math (sem random), string, table e funções básicas, com limite de instruções por passo. Esse modo não oferece isolamento completo de memória ou do sistema. Use ambiente isolado para código de origem desconhecida. O modo normal abre as bibliotecas padrão de Lua.

A aprovação automática indica que os testes existentes passaram. A revisão humana avalia a experiência e requisitos ainda sem teste.

A conversão integral JSON/Lua por passo é uma limitação para cenas grandes. Antes de migrar para ECS, medir tempo por quadro e memória com cargas crescentes.
