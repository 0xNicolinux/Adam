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

Para dois jogadores, use as chaves booleanas p1 e p2 seguidas de up/down/left/right e action/secondary/boost/mode (ex. p2action). P1 usa WASD e F/G/V/B. P2 usa setas e J/K/N/M. Cada controle ocupa a primeira vaga livre e mantém a vaga até desconectar. O primeiro também alimenta os comandos tradicionais. Toques duram pelo menos um consume.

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

`image(nome, x,y [,w,h [,opções]])` desenha um PNG ou JPG de assets/ (nome do arquivo ou chave de scene.assets). Sem w e h usa o tamanho original; com um só, mantém a proporção. `image_size(nome)` devolve os pixels. Opções: alpha, tint, angle (graus), flip, `src={x,y,w,h}` ou `src={x=0,y=0,w=32,h=32}` em pixels da imagem e filter ("linear" ou "nearest").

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

## Módulos locais e determinismo

Em `terreno.lua`, ao lado de `game.lua` e `draw.lua`, escreva `return {altura=function(x) return math.sin(x*.1)*2 end}`. Nos dois scripts use `local terreno=require("terreno")` e chame `terreno.altura(x)`. Cada VM executa o módulo uma vez e guarda o retorno. Compartilhe funções puras e mantenha o estado mutável em `s`. Recarregue o projeto para reler o código.

No modo restrito só entram arquivos regulares locais de texto de até 1 MiB com nomes de 1 a 80 letras ASCII, dígitos ou sublinhados. Omita a extensão. Não são aceitos caminhos, links simbólicos, bytecode ou dependências circulares. O modo livre mantém o require padrão para dependências externas.

## Transformações e malhas 3D

Após a câmera, agrupe peças relativas à origem local. Use graus. O ponto sofre primeiro a rotação X, depois Y e Z, e por fim a translação do exemplo. A pilha aceita 24 níveis. Feche cada grupo antes de trocar a câmera, entrar no HUD ou terminar o desenho.

```lua
gfx.push()
gfx.translate(x,y,z)
gfx.rotate(rolagem,guinada,inclinacao)
gfx.box(0,0,0, 3,.5,.5, 0xbf5731)
gfx.cylinder(1,0,0, .2,1, 0xe8d59f)
gfx.mesh("asa", {{-1,0,0},{0,0,3},{1,0,0}}, 0xeadfc6)
gfx.pop()
```

Cada trio de vértices define um triângulo. A ordem determina a normal de face para `gfx.light`. Use uma cor RGB ou uma lista de cores por vértice. A primeira chamada cria e desenha a malha. As próximas usam a geometria original com a transformação atual. Chame apenas `gfx.mesh("asa")` para evitar reconstruir tabelas. A recarga descarta o cache. Limites por canvas de 4096 IDs de até 96 bytes, 300 mil vértices por malha e 1,5 milhão no total.

Para brilho, use `gfx.blend("add")`, ajuste `gfx.alpha(.5)`, desenhe a geometria luminosa e restaure `gfx.blend("normal")` e `gfx.alpha(1)`. A mistura aditiva mantém o teste de profundidade sem escrever profundidade. Para espalhar as áreas claras já desenhadas, chame `gfx.bloom(1,.75,3)` antes dos textos. Os argumentos são intensidade (0–4), limiar (0–0,99) e espaçamento das amostras em pixels físicos (0,5–12). O efeito copia a área visível e faz uma passagem de tela. Meça o custo na resolução alvo.

## Síntese em Lua

Em 2D ou 3D, envie no início do efeito, uma vez por voz, durante o step.

```lua
s.sounds={{wave="triangle",frequency=96,duration=1,attack=0,release=0,
           volume=.12,pan=0,group="motor",loop=true}}
-- Em outro passo, ao desligar
-- s.sounds={{stop=true,group="motor"}}
```

Ondas disponíveis são sine, triangle, square, saw e noise. Frequência de 1 a 20000 Hz, duração de 0,001 a 10 segundos por voz e até 20 segundos gerados por passo. Ataque e saída lineares em segundos se repetem em cada ciclo. Para loop contínuo, escolha um número inteiro de períodos e zere os dois tempos. A síntese ocorre a 48 kHz. Os comandos são transitórios e o snapshot não guarda a posição de reprodução do mixer.

As fontes embutidas sans e bold incluem as setas ← ↑ → ↓.

## Composição e medição 2D

No draw.lua 2D, use `backdrop(id, função)` para um fundo opaco de 960 × 540. A função desenha uma vez sobre preto. As próximas chamadas com o mesmo ID copiam a textura pronta. O cache aceita 12 fundos por canvas e zera na recarga. Cada textura custa cerca de 2 MiB. Mantenha animações e estados variáveis fora do callback. Use um ID diferente para cada variante. Não aninhe fundos ou crie um fundo dentro de transform.

```lua
function draw(s)
  backdrop("dia", function()
    gradient(0,0,960,540,0x58afce,0xffe6ac,90)
  end)
  transform(280,210,-15,1.2,function()
    box(-32,-6,64,12,0xb15329)
    triangles({-8,0,0xffe566, 14,0,0xffe566, -16,24,0xc5411c})
    blend("add")
    circle(-32,0,9,0xffb039,.6)
  end)
end
```

- `transform(x,y,graus,escala,função)` compõe a origem, a rotação horária e a escala uniforme positiva. O limite é de 32 níveis, com escala acumulada até 1024. O retorno restaura a transformação e a mistura. Formas, sprites e texto TTF acompanham a rotação. A fonte de depuração do SDL acompanha posição e escala.
- `triangles(lista [,alfa])` envia um lote de até 10 mil triângulos. Cada vértice tem x, y e cor RGB. Três vértices fazem uma face. Cores diferentes geram um degradê.
- `blend("add")` soma luz. `blend("multiply")` multiplica as cores. `blend()` volta ao normal. A mistura volta ao normal no início de cada desenho.

Para medir 120 quadros reais do renderizador 2D por software, use na raiz do projeto

```sh
echo '{"steps":120,"profile_frames":true,"shot":"build/amostra.png"}' | build/adam --play --restricted --game templates/platformer --agent
```

A resposta tem o estado, as médias da simulação, do áudio e do desenho em ms (`simulation_ms`, `audio_ms`, `render_ms`), a série `frame_ms`, média, máximo, percentil 95 e `over_budget` com a quantidade acima de 16,67 ms. O intervalo é apenas o comando atual e inclui a primeira carga de arte. A gravação do arquivo e a apresentação em janela ficam fora. O modo anterior `profile:true` continua medindo a simulação acumulada. Para capturar um instante específico use `{"steps":60,"save":"build/ponto.json"}` e depois `{"load":"build/ponto.json","shot":"build/ponto.png"}` no mesmo jogo.
