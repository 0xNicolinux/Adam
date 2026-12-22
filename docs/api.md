# Adam 0.6 · API Lua

## Primeiro projeto

Execute na raiz depois de compilar. O gerador recusa pastas existentes.

```sh
python3 tools/adam.py new games/teste --brief build/briefing.json
build/adam --game games/teste --restricted --agent < games/teste/smoke.jsonl
```

A entidade actor deve terminar em x=500 no quadro 10. Altere game.lua para implementar as regras. Coloque o estado persistente em scene.json. Para outros gêneros, parta de um [modelo](agentes.md#comece-por-um-modelo).

## Entidades e componentes

A API em [src/core/api](../src/core/api) é embutida em adam_core pelo CMake e está disponível inclusive em --restricted. Componentes são campos de uma entidade JSON. Cada entidade tem id textual único, x e y no canto inicial e w e h positivos. A lista permanece não vazia no fim do passo. O desenho padrão espera color hexadecimal. O jogo pode usar outras unidades e um draw.lua.

| Lua | Efeito |
|---|---|
| adam.find(s,id) | Devolve entidade e índice Lua ou nil |
| adam.spawn(s,e) | Insere e devolve a entidade, rejeita ID duplicado |
| adam.remove(s,id) | Remove e devolve a entidade, ou nil |
| adam.each(s,"driver",fn) | Chama fn(entidade, componente) na ordem do array para componentes presentes e verdadeiros. Adie remoções e inserções até terminar o percurso |
| adam.clamp(x,lo,hi) | Limita o valor |
| adam.integrate(e,dt) | Atualiza velocidade e posição por Euler semi-implícito. O componente body aceita vx, vy, ax, ay. Use 1/60 segundo por quadro |
| adam.overlap(a,b) | Testa sobreposição estrita de retângulos alinhados aos eixos. Encostar na borda é permitido |
| adam.resolve(e,wall,r) | Move e para fora de uma parede estática pelo eixo de menor penetração e rebate a velocidade normal de body com restituição r. Use 0 para parar ou 1 para rebater |

A física é discreta. Para objetos rápidos divida o passo em subpassos e teste contatos entre eles. Não há rotação de colisores, atrito automático ou colisão contínua.

## Entradas

Valem no terminal, na janela, no 2D e no 3D. Chaves ausentes são falsas.

| Chave | Teclado | Controle |
|---|---|---|
| up down left right | WASD e setas | direcional e analógico esquerdo |
| action | Espaço | botão inferior |
| secondary | E | botão direito |
| boost | Shift | botão esquerdo |
| mode | M | botão superior |
| start | Enter | Start |
| pause | P | Back |
| restart (e reset) | R | |
| pointerX pointerY click rightClick mouse | mouse em 960 x 540 | |
| steer axis | | analógico, de -1 a 1 |

As chaves ficam verdadeiras enquanto a tecla estiver pressionada. Para menus, pausa, salto e turnos use `local tap = adam.edges(s, input)`, chamado uma vez por step: `tap.pause` só é verdadeiro no primeiro passo da pressão. A memória fica em s.keys e acompanha save e replay. Com `--play` as teclas pertencem ao jogo. Sem `--play` o runtime 2D abre o inspetor, onde Espaço, N, Tab e setas editam a cena.

## Mapas, colisão e direção

| Lua | Efeito |
|---|---|
| adam.walls(map, tamanho) | Converte linhas de texto em retângulos sólidos a partir de `#`, unindo vizinhos |
| adam.marks(map, tamanho, "o") | Lista posições de um símbolo, com x, y, col e row |
| adam.slide(e, dx, dy, walls) | Move deslizando nas paredes e devolve os contatos (nx, ny) |
| adam.sweep, adam.raycast | Primeiro contato de um retângulo ou raio |
| adam.path(grid, sx, sy, gx, gy) | Caminho mais curto em grade 1-indexada; 0 é livre |
| adam.normalize(x, y) | Direção unitária e comprimento |
| adam.follow, adam.project, adam.unproject | Câmera 2D com limites |
| adam.schedule, adam.emit, adam.poll | Temporizadores e eventos serializáveis |
| adam.random(s) | Aleatório com semente no estado. math.random não existe no modo restrito |
| adam.burst, adam.particles | Partículas determinísticas |
| adam.tween, adam.animation | Interpolação e quadros de animação |
| adam.distance3, adam.approach3, adam.overlap3 | Posições {x,y,z} |
| adam.pick(eye, alvo, fov, px, py, altura) | Ponto do chão sob o ponteiro, para a câmera em perspectiva |

No modo restrito estão disponíveis math, string, table, pairs, ipairs, next, select, tostring, tonumber, type, assert, error e print. print escreve em stderr, sem quebrar o protocolo JSON. Inteiros continuam inteiros entre passos.

## Interface, narrativa, itens e ondas

Todas guardam o estado em tabelas da cena, então valem em save e replay. Retângulos são {x,y,w,h} e têm id quando são clicáveis. tap é o retorno de adam.edges.

| Lua | Efeito |
|---|---|
| adam.menu(m, itens, tap, input) | Botões por teclado, controle e mouse. Devolve o id acionado ou nil; o foco fica em m.focus. disabled pula o item |
| adam.drag(d, tap, input, itens, zonas) | Arrastar e soltar. Enquanto arrasta, d.id, d.x, d.y; ao soltar devolve id do item e id da zona (ou nil) |
| adam.inside(r, x, y) | Ponto dentro do retângulo |
| adam.go(m,nome,quadro), adam.elapsed(m,quadro) | Máquina de estados em m.name |
| adam.transition(m,nome,quadro,duração), adam.update(m,quadro), adam.cover(m,quadro) | Troca no meio de uma cobertura; update devolve o estado em que entrou e cover a opacidade de 0 a 1 |
| adam.talk(grafo, d), adam.choose(grafo, d, n) | Diálogo com escolhas. talk devolve {id,who,text,choices,ended}; nós têm next, choices, set, add; escolhas têm to e when={chave=valor} ou {chave={">=",3}} |
| adam.give(inv,id,n,espaços), adam.take(inv,id,n), adam.count(inv,id) | Inventário em lista {id,n}. take retira tudo ou nada |
| adam.shuffle(lista, rng), adam.deal(monte,mão,n,descarte,rng), adam.move(de,para,i) | Cartas; rng={seed=n}. O topo do monte é o fim da lista |
| adam.cheapest(grade,sx,sy,gx,gy), adam.reach(grade,sx,sy,orçamento) | Caminho de menor custo e alcance. Aqui a célula é o custo para entrar e 0 bloqueia, ao contrário de adam.path |
| adam.route(e, pontos, velocidade) | Segue pontos {x,y}; e.travel é a distância andada; true no fim |
| adam.waves(w, ondas, vivos) | ondas={{delay,gap,units={...}}}. Devolve o tipo a criar ou nil; w.wave e w.done |
| adam.target(origem, lista, alcance, modo) | "near", "first" (maior travel) ou "weak" (menor hp) |
| adam.ready(obj, chave, quadro, intervalo) | Recarga |
| adam.record(s, chave, valor, "max"/"min") | Grava em s.persist se melhorou |

### Progresso entre partidas

A janela grava s.persist em `$XDG_DATA_HOME/adam/saves/<título>.json` (em geral ~/.local/share) e o recarrega antes do primeiro passo. Headless, agente, gravação e replay não leem nem gravam, salvo com `--persist arquivo.json`. Coloque ali só recordes e progresso.

## Erros

Falhas dizem arquivo e linha (pasta/game.lua:12) ou o campo do estado (s.entities[3]). Há limites: instruções por passo (inclusive fora de --restricted), 512 MB de memória Lua, 200 mil valores e 4 MB de texto no estado, 24 níveis de tabelas. O estado aceita apenas números finitos, textos, booleanos e tabelas que sejam lista contínua ou objeto de chaves textuais.

## Desenho 2D

draw.lua recebe uma cópia do estado em outra VM. Cada quadro é reconstruído a partir do estado. A tela é 960 x 540. Cores são 0xRRGGBB e alfa vai de 0 a 1.

| Função | Desenha |
|---|---|
| box(x,y,w,h,cor [,alfa]) | retângulo |
| circle(x,y,raio,cor [,alfa]) | disco |
| line(x1,y1,x2,y2,cor [,largura [,alfa]]) | linha |
| tri(x1,y1,x2,y2,x3,y3,cor [,alfa]) | triângulo |
| sprite(chave,x,y,w,h [,tinta, sx,sy,sw,sh, graus, espelho, alfa]) | PNG ou JPG declarado em scene.assets; alfa de 0 a 255 |

Valem também os comandos de [texto, imagens e formas](#texto-imagens-e-formas). `circle` e `line` têm borda suavizada; `box` e `tri` não, para peças vizinhas não mostrarem emenda. Duas chaves da cena mudam o padrão:

| Chave em scene.json | Efeito |
|---|---|
| "filter": "nearest" | imagens sem interpolação, para pixel art (padrão "linear") |
| "antialias": false | formas sem borda suavizada |

## Texto, imagens e formas

Os mesmos comandos existem no draw.lua 2D (`text(...)`) e no HUD 3D (`gfx.text(...)`, depois de gfx.overlay), em coordenadas de 960 x 540.

### Texto

`text(x,y,texto,cor [,escala])` é a fonte de blocos de 8 x 8 px por caractere (Latin-1). Com uma tabela no quinto argumento, o texto usa TTF/OTF com UTF-8:

```lua
text(480, 40, "Estação Central", 0x2b2118, {size=36, font="bold", align="center"})
text(40, 100, historia, 0x2b2118, {size=20, font="Lora.ttf", width=400})
local w, h = measure(rotulo, {size=20})
```

| Opção | Valor |
|---|---|
| size | altura em pixels (24) |
| font | "sans" (padrão), "bold" (ambas Noto Sans, embutidas) ou um .ttf/.otf em assets/ |
| align | "left", "center" ou "right": x é a âncora |
| valign | "top", "middle", "bottom" ou "baseline": y é a âncora |
| width | quebra as linhas nessa largura; "\n" também quebra |
| alpha | 0 a 1 |

`measure(texto [,escala ou opções])` devolve largura e altura. Fontes do jogo precisam de licença que permita redistribuição; registre-a em assets/CREDITOS.md.

### Imagens

`image(nome, x,y [,w,h [,opções]])` desenha um PNG ou JPG de assets/ (nome do arquivo ou chave de scene.assets). Sem w e h usa o tamanho original; com um só, mantém a proporção. `image_size(nome)` devolve os pixels. Opções: alpha, tint, angle (graus), flip, `src={x,y,w,h}` em pixels da imagem e filter ("linear" ou "nearest").

### Formas

`pontos` é uma lista plana `{x1,y1,x2,y2,...}`. Onde aparece `tinta`, vale uma cor ou um degradê `{from=cor, to=cor, angle=graus}` (90 vai de cima para baixo, 0 da esquerda para a direita).

| Função | Desenha |
|---|---|
| polygon(pontos, tinta [,alfa]) | polígono simples, côncavo ou convexo |
| outline(pontos, cor [,largura [,alfa [,aberto]]]) | contorno, ou linha quebrada se aberto |
| round_box(x,y,w,h,raio, tinta [,alfa]) | retângulo arredondado |
| round_frame(x,y,w,h,raio, cor [,largura [,alfa]]) | contorno arredondado |
| ring(x,y,raio, cor [,largura [,alfa]]) | contorno de círculo |
| gradient(x,y,w,h, de, para [,ângulo [,alfa]]) | retângulo em degradê |

## Desenho 3D

Cena com `"dimension":3, "renderer":"lua"`. Y aponta para cima. Chame gfx.camera antes da geometria e gfx.overlay antes do HUD. A janela pode ser redimensionada; a imagem mantém 16:9.

| Função | Desenha |
|---|---|
| gfx.gradient(topo, base) | fundo em degradê |
| gfx.shader(nome [,tempo, a,b,c,d]) | shaders/nome.glsl na tela inteira |
| gfx.camera(ex,ey,ez, ax,ay,az, fov, true) | perspectiva. Sem true, fov vira a altura ortográfica |
| gfx.box(x,y,z, w,h,d, cor [,giro ou opções]) | caixa; opções: texture, tile, angle, unlit, filter |
| gfx.plane(x,y,z, w,d, cor [,opções]) | retângulo horizontal, com as mesmas opções |
| gfx.billboard(nome, x,y,z, w,h [,opções]) | imagem virada para a câmera, apoiada em y |
| gfx.light{...} | luz do quadro e sombras |
| gfx.ball(x,y,z, rx,ry,rz, cor [,detalhe]) | esfera achatável |
| gfx.cylinder(x,y,z, raio,altura, cor [,lados [,raioTopo]]) | cilindro, cone ou pirâmide |
| gfx.model(nome, x,y,z [,escala, giro, tinta]) | assets/nome.glb, pose estática, textura PNG ou JPG |
| gfx.line(x1,y1,z1, x2,y2,z2, cor) | linha |
| gfx.alpha(a) | transparência dos desenhos seguintes; volte para 1 |
| gfx.fog(cor, inicio, fim) | névoa; gfx.fog() desliga |
| gfx.rect, gfx.disc e os de [texto, imagens e formas](#texto-imagens-e-formas) | HUD em 960 x 540 |

Desenhe o transparente depois do opaco. A janela usa MSAA 4x quando o driver permite.

`gfx.gradient(topo, base)` cobre a tela; com seis ou mais argumentos é o retângulo em degradê do HUD. Em texturas, `tile` é o tamanho em unidades do mundo de cada repetição (sem ele, uma por face); a cor multiplica a imagem (0xffffff mantém). Billboards aceitam alpha, tint, flip, `src`, filter, `anchor="center"`, `upright=false` (inclina junto com a câmera) e `lit=true` (recebe a luz, mas não sombras). Eles projetam a silhueta de frente para a luz.

### Luz e sombras

Sem `gfx.light` o sombreamento é o padrão fixo, sem sombras. Chame antes da geometria, em todo quadro:

```lua
gfx.light{direction={-0.5, 1, 0.3}, color=0xfff0d0, intensity=0.8,
  ambient=0.45, ambient_color=0xcfe0ff, shadows=true, shadow_area=24}
```

| Campo | Padrão | Uso |
|---|---|---|
| direction | {-0.42,0.78,0.46} | vetor que aponta para a luz |
| color, intensity | branco, 0.7 | luz direcional |
| ambient_color, ambient | branco, 0.45 | luz ambiente |
| shadows | false | shadow map |
| shadow_strength | 1 | 0 a 1 |
| shadow_area | 24 | lado da região com sombra; menor fica mais nítida |
| shadow_center | alvo da câmera | centro dessa região |
| shadow_size | 2048 | resolução do mapa |

Com `shadows`, draw é chamada duas vezes por quadro (três no primeiro): não acumule estado em variáveis globais do draw.lua.

### Shaders

O arquivo define `void main()` e pode usar os uniforms uResolution, uTime e uParams (vec4). O cabeçalho `#version` é substituído, então estudos GLSL ES 3.00 de tela inteira funcionam sem edição. Erros de compilação mostram o arquivo e a linha. Veja o [shader de teste](../tests/fixtures/canvas3d/shaders/sky.glsl). Raymarching pesado custa caro nas capturas sem janela.

## Áudio

`s.sound=hz` toca um bipe (negativo no 3D é explosão). Para arquivos, declare `"wav":{"coin":"coin.wav"}` na cena e acrescente em cada passo `s.sounds={{key="coin", volume=0.6}}`. Campos opcionais: group, loop, pan, stop.

## Apresentação sem draw.lua

O 2D desenha as entidades como retângulos com o campo color em hexadecimal. O inspetor também aceita `"assets"`, labels e divider na cena.

## Reproduzir falhas

```sh
build/adam --game games/teste --headless --auto --frames 600 --trace build/run.jsonl --record build/inputs.jsonl
python3 tools/adam.py changes build/run.jsonl won
python3 tools/adam.py changes build/run.jsonl entities.actor.body.vx
build/adam --game games/teste --headless --replay build/inputs.jsonl --frames 425 --shot build/frame425.bmp
```

F5 recarrega as regras, F6 salva e F9 restaura na janela. F12 captura.

O trace guarda a entrada e o estado completo após cada passo. Ele cresce com o número de entidades e quadros. A fita de replay guarda só comandos e inclui edições. O leitor de mudanças aceita caminhos separados por ponto e identifica entidades pelo id. O primeiro registro estabelece o valor inicial observado. A saída padrão permanece JSON. Erros da simulação em stderr trazem quadro e entrada. Uma captura por --agent exige a chave shot na linha JSON. Compare state.json e as capturas no diretório impresso por `adam.py check`. Não execute candidatas desconhecidas fora de um ambiente isolado.
