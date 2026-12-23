# Criar e revisar jogos com a Adam

Leia o [modo padrão](../AGENTS.md) e as skills indicadas pelo usuário. Execute os comandos na raiz. Para o primeiro teste, use pastas novas em build/. Para guardar o projeto, escolha games/nome, pasta local e fora do Git.

## Preparar

```sh
cmake -S . -B build
cmake --build build
cmake -S . -B build/fps -DADAM_3D=ON -DADAM_BOX2D=ON
cmake --build build/fps
python3 tools/adam.py doctor
ctest --test-dir build/fps --output-on-failure
```

O segundo build requer C, C++20 e OpenGL. O CMake baixa GLM, Jolt e Box2D. O diagnóstico procura executáveis nos caminhos padrão e ferramentas no PATH. Ele não testa drivers. Para outra configuração, passe o caminho do binário em --exe ao comando check.

## Comece pelo briefing

Jogo novo exige respostas do usuário sobre estilo, direção de arte, inspirações, escopo, plataforma/controles e assets. O fluxo completo está em [adam-briefing](../.agents/skills/adam-briefing/SKILL.md).

```sh
python3 tools/brief.py perguntas                      # o que perguntar
python3 tools/brief.py modelo build/briefing.json     # preencher com as respostas
python3 tools/brief.py conferir build/briefing.json   # o que ainda falta
```

`new` exige `--brief arquivo.json` e copia o briefing para `brief.json` do jogo. `--sem-briefing` existe apenas para testes automatizados e CI. O campo `briefing` do report.json mostra ok, teste, incompleto ou ausente.

## Comece por um modelo

Os modelos são esqueletos de **mecânica**, não de estilo. Escolha pela jogabilidade mais próxima. Todos têm fim de partida, reinício, fita de teste e expectativa. A arte é provisória de propósito: substitua o bloco `theme` de scene.json (cores e textos) e o draw.lua (formas, HUD e telas) conforme o briefing. O texto dos modelos é TTF: `theme.font` e `theme.titleFont` aceitam um .ttf ou .otf de assets/ (padrão: Noto Sans). Imagens, formas, luz e sombras estão na [API](api.md#texto-imagens-e-formas).

| --template | Base para |
|---|---|
| platformer | salto, coleta, fases em mapa de texto, câmera |
| shooter | ação vista de cima, ondas, mira no mouse, partículas |
| tactics | turnos, puzzle em grade, roguelike, clique para andar |
| narrativa | histórias com escolhas, visual novel, aventura de diálogos, quiz |
| cartas | cartas, tabuleiro, puzzle de arrastar e soltar, menus por controle |
| torres | defesa de torres, gerência com loja, ondas e rotas |
| arena3d | 3D com primitivas, salto, perseguição |
| dungeon3d | 3D com modelos GLB e sons (CC0, Kenney, provisórios), labirinto com perseguidor |

```sh
python3 tools/adam.py new games/meu-jogo --template platformer --brief build/briefing.json
python3 tools/adam.py check games/meu-jogo --shot
```

Depois de mudar as regras, atualize smoke.jsonl e expected.json para descrever o resultado esperado do jogo novo. Para outros gêneros, parta do modelo com a mecânica mais próxima e escreva as regras novas em game.lua.

## Assets

```sh
python3 tools/install_assets.py --list
python3 tools/install_assets.py                  # ~62 MB, CC0, conferidos por SHA-256
python3 tools/asset.py find tree --kind modelo
python3 tools/asset.py add "caminho/listado" --game games/meu-jogo --name arvore
```

O dungeon3d pede `python3 tools/install_assets.py mini-dungeon interface-sounds` e ffmpeg. Os pacotes ficam fora do repositório; cada jogo recebe só o que usa, com assets/CREDITOS.md. Veja [a galeria](galeria.md) e as [referências locais](referencias-locais.md).

## Criar, jogar sem janela e conferir

```sh
python3 tools/adam.py new build/alvo --dim 2d --brief build/briefing.json
python3 tools/adam.py check build/alvo --shot --out build/revisao-alvo
python3 tools/adam.py new build/cena --dim 3d --brief build/briefing.json
python3 tools/adam.py check build/cena --shot --out build/revisao-cena
python3 tools/adam.py changes build/revisao-cena/trace.jsonl won
python3 tools/adam.py changes build/revisao-cena/trace.jsonl entities.actor.position.0
```

Em 2D, o personagem encosta no alvo com x=500 no quadro 10. Em 3D, o personagem chega ao alvo em até 60 quadros. Confira a mensagem "Objetivo alcançado" na imagem. Sem --shot, nenhuma captura exige contexto gráfico. Com --shot no Linux, o verificador seleciona o driver offscreen. O 3D ainda requer OpenGL para a imagem.

Os comandos recusam pastas de destino existentes. Omita --out para criar uma pasta por tentativa. O verificador executa duas partidas independentes e compara o estado de cada quadro. O código de saída zero indica que os estados coincidiram e as condições finais passaram. A avaliação humana da imagem e da jogabilidade continua pendente.

| Arquivo | Uso |
|---|---|
| scene.json | Estado inicial. Mantenha ids únicos e estáveis. |
| game.lua | Implemente step(s, input), devolvendo s. Guarde o progresso na cena. O núcleo avança frame a 60 Hz. |
| smoke.jsonl | Uma linha por ação, como `{"steps":60,"input":{"right":true}}`. O verificador aceita de 1 a 10 mil passos no total e até 60 segundos por execução. |
| expected.json | Condições finais exatas, como `{"won":true,"frame":60}`. Para tolerâncias físicas, calcule um indicador booleano no jogo. |
| report.json | Resultado, diretório e primeira falha detectada. Leia também trace.log e replay.log. |
| inputs.jsonl, trace.jsonl, replay.jsonl, state.json | Entradas expandidas, dois históricos de estado e último estado da primeira partida. |
| review.bmp ou review.png | Captura final opcional do replay. |

Para reproduzir uma falha, preserve a primeira pasta e rode novamente com outro destino. Para testar o diagnóstico, altere o quadro esperado para -1 em uma cópia descartável. O relatório deve apontar o campo frame. Restaure a expectativa e repita. Não flexibilize o critério para ocultar um defeito.

## Modificar o jogo

**2D.** Consulte a [API Lua](api.md). A entidade usa x e y no canto superior esquerdo, w e h positivos e velocidade em pixels por segundo. O campo opcional physics aceita static ou dynamic no build com Box2D. Teste com `python3 tools/adam.py check build/alvo --exe build/fps/adam` depois de atualizar regras e expectativas.

Para uma queda simples, use uma entidade dinâmica acima de outra estática e uma função step que apenas devolva s. O [teste de queda](../tests/box.py) contém a cena completa. O motor integra os retângulos após step. Não chame adam.integrate nesses corpos. A gravidade aponta para baixo, com 64 pixels por metro e quatro subpassos. O adaptador recria o mundo a cada quadro para manter o estado serializável. Limite de 256 corpos, sem rotação, juntas ou persistência de contatos. Use em cenas pequenas.

**3D.** O caminho recomendado é `"renderer":"lua"` com draw.lua (modelos arena3d e dungeon3d, ou `new --dim 3d`, que já vem com draw.lua): a apresentação é livre e usa primitivas, GLB e shaders, conforme a [API](api.md). Sem esse campo, o Studio trata a cena como no editor: um modelo GLB por entidade sobre um chão fixo de areia e mar, sem apresentação própria; use só para montar cenas. A física Jolt é usada por jogos em C++.

Para consultar os dois projetos diretamente, use os comandos abaixo. Cada linha de entrada produz um estado. O modo restrito de Lua limita funções e instruções. Isole projetos desconhecidos em ambiente separado.

```sh
build/adam --restricted --game build/alvo --agent < build/alvo/smoke.jsonl
build/fps/studio --play build/cena --agent < build/cena/smoke.jsonl
```

Para o usuário jogar em uma janela, use `build/adam --game build/alvo` ou `build/fps/studio --play build/cena`. Os [controles](api.md#entradas) são os mesmos nos dois; Esc encerra. Agentes só devem abrir janelas a pedido do usuário.
