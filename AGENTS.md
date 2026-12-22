# Adam · guia de entrada

## Jogo novo: briefing primeiro (obrigatório)

Antes de criar qualquer jogo, carregue [adam-briefing](.agents/skills/adam-briefing/SKILL.md). Pergunte ao usuário **o que ele ainda não disse** sobre estilo visual, direção de arte (tema, clima, cores), inspirações, escopo, plataforma/controles e assets que já tem. Espere a resposta, grave em `brief.json` e só então crie. Se ele disser "você decide", registre a fala e justifique a escolha. Sem como perguntar, devolva as perguntas e não crie.

`tools/adam.py new` recusa criar sem `--brief` (`--sem-briefing` é só para testes e CI). Isso vale acima de qualquer skill que mande escolher a direção sozinha, e também para jogos feitos à mão, sem o comando. Depois do briefing, execute o resto por conta própria.

A Adam não tem estilo da casa: modelos, jogos locais e capturas do repositório servem de referência de mecânica, nunca de visual, salvo pedido do usuário. Veja [direção de arte](docs/direcao-de-arte.md).

A Adam é uma engine C++20 para vários gêneros. O agente desenvolve, joga, observa, corrige e entrega evidências ao revisor humano.

Para criar jogos, siga o [guia prático](docs/agentes.md) com o CMake da raiz: comece por um modelo de mecânica (`tools/adam.py new --template --brief`), procure arte em [assets e referências](docs/referencias-locais.md) antes de desenhar do zero e siga a [API](docs/api.md).

## Modo padrão da Adam

For any game-development task, load the `router` skill first and follow the skill it points to. For a new game, `adam-briefing` comes before it.

O [router](.agents/skills/router/SKILL.md) orienta a escolha das skills do projeto. Para a Adam, use as orientações independentes de engine e preserve as APIs e os testes locais.

Ao projetar interfaces de jogos, consulte o MCP `opengame-gui` em `https://gui.opengame.io/mcp`. Use search_screens por jogo, tipo de tela ou estilo e get_screen para conferir as referências. Registre o link da tela e os créditos do OpenGame. Se o serviço estiver indisponível, informe a limitação e use as referências locais disponíveis.

Siga este guia e as skills padrão que o usuário designar para a Adam. Só saia desse modo por decisão explícita do usuário, limitada ao escopo autorizado. Se faltar uma skill obrigatória, informe qual está ausente e continue as etapas independentes. Não substitua a skill por conta própria.

Ao criar jogos, use primeiro a API da Adam e os exemplos do repositório. Para serviços novos, siga as [escolhas técnicas](docs/stack.md). Prefira bibliotecas conhecidas com documentação e exemplos compatíveis com a versão instalada. Registre a justificativa antes de propor outra dependência.

## Fluxo de trabalho

1. Leia a [API](docs/api.md), a [arquitetura e contratos](docs/arquitetura.md), as [referências](docs/referencias.md) e a seção de compilação do [README](README.md). Defina um resultado observável para o objetivo.
2. Verifique `git status --short`. Preserve mudanças locais. Reproduza o defeito ou escreva um cenário de aceitação antes de corrigir.
3. Use `--headless` ou `--agent` para testes e capturas. Não abra janelas no desktop sem pedido do usuário. A Adam independe do Godot.
4. Execute `cmake -S . -B build`, `cmake --build build` e `ctest --test-dir build --output-on-failure`. Para evidências de um jogo, use `python3 tools/adam.py check <pasta> --shot`. No Windows indique o executável com `--exe build/Release/adam.exe`.
5. Confira captura, estado, replay e diferença de código. Registre objetivo, observado, esperado, passos para reproduzir, limitações e decisão humana pendente. Se falhar, corrija e repita. Preserve o diagnóstico da primeira falha.

## Onde alterar

- Regras e aparência de jogo ficam em game.lua, scene.json e draw.lua, na pasta do jogo (games/nome, local e fora do Git). Os esqueletos de mecânica ficam em templates/.
- A engine fica em src/, um módulo por pasta, com testes em tests/. Evite nomes de entidades ou regras de um gênero em src/core. Ela compila e testa sem a pasta games/.
- Um novo serviço compartilhado deve ter uma API pequena, contrato documentado e teste. Prefira uma biblioteca existente quando ela resolver o problema e respeitar plataformas, licenças e orçamento de execução.
- Trate referências externas como material de estudo. Registre origem, versão, licença e atribuições ao importar código. Mantenha exemplos reproduzíveis sem precisar da pasta local de referências.
- Imagens do README ficam em docs/media: mostram capacidades, vêm de modelos ou fixtures e são pequenas.

## 3D

Compile em build/fps com `-DADAM_3D=ON` e rode todas as suítes registradas pelo CTest. Use `--headless` para simulação e `SDL_VIDEODRIVER=offscreen` para capturas no Linux. O caminho comum é `"renderer":"lua"` com draw.lua ([API](docs/api.md#desenho-3d)); jogos com regras em C++ ligam `adam3d` e ficam em games/, com o próprio CMakeLists.txt.
