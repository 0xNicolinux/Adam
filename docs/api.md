# API Lua

> **Descreve a 2.0**, que está na branch `main`. A 3.0 está sendo reescrita: veja o [plano](plano-3.0.md).

Uma pasta de jogo:

| Arquivo | Papel |
|---|---|
| scene.json | Estado inicial e configuração |
| game.lua | `function step(s, input)`: muda `s` e devolve `s`, 60 vezes por segundo |
| draw.lua | `function draw(s)`: desenha o estado, sem poder mudá-lo |
| assets/ | Imagens, sons e fontes |
| nome.lua | Módulos seus, com `require("nome")` |

```lua
-- game.lua
function step(s, input)
  local hero = adam.find(s, "hero")
  if input.right then hero.x = hero.x + 4 end
  return s
end
```

```lua
-- draw.lua
function draw(s)
  box(0, 0, 960, 540, 0xf4efe4)
  local hero = s.entities[1]
  circle(hero.x, hero.y, 16, 0x3b5b83)
end
```

## O estado

Tudo o que o jogo precisa lembrar fica em `s`. Variáveis locais fora de `step` se perdem num save, e o `check` reprova o jogo que depende delas.

- Aceita números finitos, textos UTF-8, booleanos e tabelas que sejam lista contínua ou objeto com chaves de texto. Função, referência circular e tabela mista são erro. Tabela vazia volta como tabela vazia.
- `s.frame` conta os quadros e é da engine: vale 0 na primeira chamada de `step`.
- `s.entities`, se existir, é uma lista de tabelas com `id` único; `x`, `y`, `w` e `h`, quando existem, são números. `x` e `y` são o canto superior esquerdo.
- `s.persist` guarda recordes e progresso entre partidas. A janela grava em `~/.local/share/adam/saves/<título>.json` (`%APPDATA%` no Windows). Sem janela, só com `--persist arquivo`.

Chaves de scene.json que a engine lê:

| Chave | Efeito |
|---|---|
| title | nome da janela e do arquivo de progresso |
| screen | `{"w":960,"h":540}` é o padrão. Com `"pixel":true`, nada é suavizado e a janela amplia por números inteiros |
| bindings | teclas extras: `{"mapa":"Tab"}` cria `input.mapa` ([nomes](https://wiki.libsdl.org/SDL3/SDL_Scancode)) |
| escape | `"pause"` faz o Esc valer como pause; o jogo fecha com `s.quit = true`. O padrão, `"quit"`, fecha a janela |
| seed | semente de `adam.random(s)` |
| smooth | campos suavizados em telas acima de 60 Hz. O padrão é `["entities.*.x","entities.*.y","cam.x","cam.y"]`; `false` desliga. Um salto maior que 1/8 da tela conta como teletransporte. Capturas não mudam |

## O Lua daqui

Lua 5.4 com `math`, `string`, `table`, `require` e as funções básicas. Não há `io`, `os`, `load`, `pcall` nem `math.random`. `print` escreve em stderr.

`pairs` percorre sempre na mesma ordem: listas pela posição, o resto pelos números e depois pelos textos em ordem alfabética. `next(t)` só serve para saber se a tabela está vazia.

Limites: 2 milhões de instruções por passo e por desenho, 512 MB de memória, 200 mil valores, 4 MB de texto e 24 níveis no estado. Erros dizem arquivo e linha (`meu-jogo/game.lua:12`), e o estado continua o do quadro anterior.

## Entradas

Chaves ausentes são falsas. Ficam verdadeiras enquanto a tecla está apertada; um toque rápido vale pelo menos um passo.

| Chave | Teclado e mouse | Controle |
|---|---|---|
| up down left right | WASD e setas | direcional e analógico esquerdo |
| action | Espaço | botão inferior |
| secondary | E | botão direito |
| boost | Shift | botão esquerdo |
| mode | M | botão superior |
| start | Enter | Start |
| pause | P | Back |
| restart | R | |
| pointerX pointerY click rightClick wheel | mouse, em coordenadas da tela do jogo | |
| axisX axisY · aimX aimY | | analógico esquerdo · direito, de -1 a 1 |
| prev next · zl zr | | botões de ombro · gatilhos (`triggerL` e `triggerR` dão de 0 a 1) |
| stickL stickR | | apertar os analógicos |
| device | ausente | xbox, playstation, switch ou deck: o que foi usado por último |
| away | a janela perdeu o foco; use para pausar | o controle foi desligado: vale um quadro |
| pressed | nome da tecla | `pad:a`, `pad:leftshoulder`…; só no quadro em que foi apertado |

Para dois jogadores, use `p1` e `p2` antes do nome (`p2action`); sem prefixo vale qualquer controle. No teclado, P1 usa WASD com F, G, V e B; P2 usa setas com J, K, N e M.

Para menus, saltos e turnos, use `local tap = adam.edges(s, input)` uma vez por passo: `tap.action` só é verdadeiro no primeiro quadro.

## adam.*: entidades e números

Vale em game.lua e, para contas, também em draw.lua. O código está em [src/api](https://github.com/0xNicolinux/Adam/blob/main/src/api).

| Função | Efeito |
|---|---|
| find(s, id) | entidade e posição na lista, ou nil |
| spawn(s, e) · remove(s, id) | cria (id repetido é erro) · remove e devolve |
| each(s, "campo", fn) | chama `fn(entidade, valor)` para quem tem o campo; pode criar e remover dentro |
| overlap(a, b) · inside(r, x, y) | retângulos se sobrepõem · ponto dentro do retângulo |
| clamp(x, min, max) · normalize(x, y) | limita · direção unitária e comprimento |
| whole(v, min, nome) | confere que é inteiro a partir de min |
| random(t) · shuffle(lista, t) | sorteio entre 0 e 1 com semente em `t.seed` · embaralha |

Use uma tabela de semente para cada assunto (`s`, `s.efeitos`, `s.loja`), para um efeito não mudar a sorte do jogo.

## adam.*: tempo

| Função | Efeito |
|---|---|
| edges(s, input) | teclas que acabaram de ser apertadas |
| schedule(s, id, espera, nome [, dados [, período]]) · cancel(s, id) | agenda um evento, em quadros |
| emit(s, nome, dados) · poll(s) | emite · lista `{name, data, frame, timer}` deste passo (chame uma vez) |
| ready(obj, chave, s.frame, intervalo) | recarga: true no máximo uma vez por intervalo |
| tween(a, b, passou, duração, curva) | linear, in, out, smooth, back, bounce |
| animation({frames=, ticks=, loop=}, quadro) | valor, índice e se terminou |
| go(m, nome, quadro) · elapsed(m, quadro) | máquina de estados em `m.name` |
| transition(m, nome, quadro, duração) · update · cover | troca de tela no meio de uma cobertura; `cover` devolve a opacidade |

## adam.*: mapa e movimento

| Função | Efeito |
|---|---|
| walls(mapa, tamanho [, "#"]) | retângulos sólidos a partir de linhas de texto |
| marks(mapa, tamanho, "o") | posições de um símbolo, com x, y, col e row |
| slide(e, dx, dy, paredes) | move deslizando nas paredes, sem atravessar; devolve os contatos (nx, ny, id) |
| sweep · raycast(x, y, dx, dy, paredes) | primeiro contato de um retângulo ou raio, com `t` de 0 a 1 |
| integrate(e, dt) · resolve(e, parede, rebote) | velocidade em `e.body` · tira de dentro da parede |
| grid(mapa [, "#"]) | grade de custos: 1 onde se anda, 0 no sólido |
| path(grade, x, y, x2, y2) | menor caminho em `{x=,y=}` e o custo. Cada célula é o custo para entrar; **0 bloqueia** |
| reach(grade, x, y, orçamento) | células ao alcance, com custo |
| route(e, pontos, velocidade) | anda pela rota; true no fim |
| project(cam, x, y [,profundidade]) · unproject | mundo para tela e de volta. `cam = {x=, y=, zoom=}` olha para o centro |
| follow(cam, x, y, mistura, limites) | aproxima a câmera sem mostrar fora de `{x=,y=,w=,h=}` |
| burst(fx, n, opções) · particles(fx) | cria · avança partículas em `fx.particles`. Opções: x, y, speed, variation, angle, spread, gravity, life, size, color, width, height (área de saída), drag (freio por segundo), spin (graus/s), size_end, color_end, fade, image |
| draw_particles(fx) | em draw.lua, desenha `fx.particles` com tudo isso |

Se a tela não for 960 × 540, ponha `w` e `h` também na câmera.

## adam.*: personagem de plataforma

```lua
function step(s, input)
  local tap = adam.edges(s, input)
  if s.frame == 0 then s.walls = adam.solids(s.map, 16) end
  local m = adam.runner(adam.find(s, "hero"), input, tap, s.walls, {unit=16, run=9})
  if m.did.jump then adam.play(s, "pulo") end
  return s
end
```

| Função | Efeito |
|---|---|
| solids(mapa, tamanho [, legenda]) | peças do mapa: `#` sólido, `=` atravessável, `/` rampa que sobe, `>` ou `\\` rampa que desce |
| runner(e, input, tap, peças, ajustes) | corre, pula, desliza e pula na parede, dá dash. Usa left, right, up, down, action e boost; baixo + pulo desce da atravessável |
| carry(peça, x, y) | move uma plataforma. Com `id`, ela leva quem está em cima; as sólidas empurram |

A velocidade fica em `e.body`, em px/s. O resto fica em `e.move`: `state` (idle, run, jump, fall, wall, dash), `face`, `ground`, `wall`, `crushed` e `did`, com o que aconteceu neste passo (jump, wall, dash, land).

Os ajustes usam blocos de `unit` pixels: `run`, `jump` (altura), `rise` (quadros até o topo), `dash`, `dashes` (0 desliga), `wall=false`. As dez tolerâncias também são ajustes, e 0 desliga cada uma: `coyote`, `buffer`, `apex`, `corner`, `dash_corner`, `pop`, `lift`, `wall_reach`, `super_reach` e `regret`. A lista completa, com os valores, está em [corpo.lua](https://github.com/0xNicolinux/Adam/blob/main/src/api/corpo.lua). O modelo `platformer` usa tudo.

## adam.*: fases do LDtk

Desenhe as salas no [LDtk](https://ldtk.io) (gratuito, código aberto) e ponha `mundo.ldtk` e as imagens dos blocos em `assets/`. Nas camadas IntGrid, os valores chamados `solid`, `oneway`, `slope_up` e `slope_down` viram paredes para `adam.runner`; os outros viram `room.zones[nome]`. Deixe "Save levels separately" desmarcado.

```lua
-- game.lua
local mundo = adam.world("mundo")
local room, busy = adam.visit(s.place, mundo, hero, s.cam)   -- s.place começa {}
if busy then return s end                                     -- câmera passando de uma sala a outra
adam.runner(hero, input, tap, room.walls)
for _, porta in ipairs(adam.things(mundo, "Porta", room.id)) do
  if tap.up and adam.overlap(hero, porta) then adam.travel(s.place, mundo, hero, porta) end
end
-- draw.lua
camera(s.cam, function() adam.draw_room(mundo, s.place.room, s.cam) end)
box(0, 0, 480, 270, 0x000000, s.place.cover or 0)             -- escurece ao usar a porta
```

| Função | Efeito |
|---|---|
| world(nome, tipos) | lê `assets/nome.ldtk`. `rooms[id]` tem x, y, w, h, walls, zones, things, layers, color e fields, em pixels do mundo; cada sala só é montada quando alguém a usa. `tipos` troca os nomes: `{terra={}, ponte={oneway=true}}` |
| visit(lugar, mundo, herói, cam, opções) | acompanha o herói de sala em sala com a câmera presa nela. Opções em quadros: `slide` 30, `fade` 40; e `blend` 0.15. `lugar.lost` avisa que ele saiu do mundo |
| things(mundo, tipo, sala) | objetos com id, kind, x, y, w, h e fields; pontos do editor já vêm em pixels |
| travel(lugar, mundo, herói, porta, campo) | leva ao objeto apontado pelo campo de referência (`target`) |
| rest(lugar, herói) · back(lugar [, true]) | marca o ponto de retorno · volta a ele, ou à entrada da sala com `true` |
| draw_room(mundo, sala, cam, camadas) | só em draw.lua; desenha os blocos à vista. `camadas` escolhe quais: `{"Fundo"}` ou `function(nome)` |
| minimap(mundo, lugar, x, y, w, h, opções) | só em draw.lua; salas já vistas, com a atual em destaque |

## adam.*: luta

| Função | Efeito |
|---|---|
| area(e, caixa, face) | caixa relativa à entidade, espelhada quando ela olha para a esquerda |
| strike(golpe, área, alvos, face) | aplica `{damage, push, lift, safe, stun, flash}` em quem tem `hp` e está na área; cada golpe acerta cada alvo uma vez. `alvo.hurt` é a área que leva dano. Devolve os atingidos |
| recover(e) | conta `safe`, `stun` e `flash`, uma vez por passo; false enquanto atordoado |
| impact(s, {freeze=, shake=}) · frozen(s) · shake(s, escala) | congela e treme · no começo do step, true enquanto congelado · deslocamento para o draw |
| fight(e, livro, semente) | padrões de um chefe: aviso, golpe, recuperação, sequências, sorteio sem repetir e fases por vida. Devolve `e.act` |
| shoot(lista, tiro, {n, spread, angle, speed}) | cria um tiro, um leque ou um círculo (360) |
| shots(lista, limites, fn) | avança todos; `fn(tiro)` devolve true para apagar |
| touches(tiro, retângulo) · aim(a, b) | disco contra retângulo · ângulo de a para b |

O modelo `chefe` mostra uma luta inteira em duas fases. Mil tiros custam uns 2 ms de regras por passo.

## adam.*: folhas de sprites

Uma folha é `assets/nome.png` com `assets/nome.json`, no formato do Aseprite: etiquetas viram animações, fatias viram áreas e o texto livre de um cel vira evento. [Como fazer uma](assets.md#folhas-de-sprites).

```lua
-- game.lua
local now = adam.animate(hero, "heroi", hero.move.state, {links={["run>idle"]="freia"}})
if now.event == "passo" then adam.play(s, "passo") end
local golpe = adam.slice(hero, "golpe")   -- só existe nos quadros em que a fatia existe
if golpe then adam.strike(hero.attack, adam.area(hero, golpe), s.inimigos) end
-- draw.lua
adam.sprite(hero, {filter="nearest", flash=hero.flash and 1 or 0})
```

| Função | Efeito |
|---|---|
| animate(e, folha, animação, opções) | avança ou troca a animação; devolve `{frame, event, done}`. Opções: `once`, `again`, `speed` e `links`, passagens tocadas uma vez entre duas animações (`"*>idle"` vale de qualquer uma) |
| slice(e, fatia, escala) | área da fatia no quadro atual, ou nil |
| squash(e, sx, sy) | estica ou achata; volta sozinho |
| sprite(e, opções) | só em draw.lua. O pivô da folha fica no meio dos pés; espelha pela `face`. Opções: `x`, `y`, `scale`, `flip`, `angle`, `alpha`, `tint`, `filter`, `flash` |
| sheet(folha) · data(nome) | a folha lida · qualquer `assets/nome.json` como tabela, para dados que não mudam |

## adam.*: física

Para corpos que caem, empilham, quicam e giram. Um personagem de plataforma fica melhor com `runner`.

```lua
-- scene.json: {"id":"caixa","x":100,"y":0,"w":32,"h":32,"physics":"dynamic"}
function step(s, input)
  adam.physics(s)          -- ou adam.physics(s, gravidade); o padrão é 980 px/s²
  return s
end
```

`e.physics` é `"dynamic"`, `"static"`, `"kinematic"` ou `{type=, shape="box"|"circle", friction=, bounce=, density=, fixed=}` (`fixed` não gira). A velocidade fica em `e.body.vx`, `vy` (px/s) e `spin` (graus/s), o giro em `e.angle` e quem está encostando em `e.contacts` (ids). Mude esses campos à vontade antes da chamada. São até 512 corpos; não há juntas.

## adam.*: interface e gêneros

| Função | Efeito |
|---|---|
| menu(m, itens, tap, input) | botões por teclado, controle e mouse; devolve o id acionado; foco em `m.focus`. Itens: `{id, x, y, w, h, disabled}` |
| drag(d, tap, input, itens, zonas) | arrastar e soltar; ao soltar devolve o item e a zona |
| talk(grafo, d) · choose(grafo, d, n) | diálogo com escolhas, variáveis e condições (veja o modelo narrativa) |
| give(inv, id, n, espaços) · take · count | inventário em lista `{id, n}` |
| deal(monte, mão, n, descarte, semente) · move(de, para, i) | cartas; o topo é o fim da lista |
| waves(w, ondas, vivos) | `{{delay=, gap=, units={...}}}`; devolve o tipo a criar |
| target(origem, lista, alcance, modo) | "near", "first" ou "weak" |
| record(s, chave, valor, "max"/"min") | grava em `s.persist` se melhorou |

## adam.*: opções, saves e controle

As preferências ficam em `s.persist.settings` e a engine obedece: `sound` e `volumes` (por grupo, 0 a 1), `fullscreen`, `shake`, `vibration`, `text` (tamanho do texto), `vsync`, `fps` (limite; 0 é sem limite), `meter` (mostra a taxa de quadros), `video` e `keys`.

```lua
local o = {music={"music"}, effects={"sfx"}, actions={{id="action", name="Pular"}, {id="boost", name="Correr"}}}
if s.options then adam.options(s, tap, input, o) return s end   -- aberto
if escolhido == "opcoes" then s.options = {} end                -- abre
-- draw.lua: adam.draw_options(s, o, {ink=0xffffff, focus=0xffd080})
```

| Função | Efeito |
|---|---|
| options(s, tap, input, o) | menu pronto: volumes, tela cheia, tremor, vibração, tamanho do texto, tela e desempenho, e troca de botões. true enquanto aberto |
| options_note(s) | o que faz a opção em foco nas páginas de tela e de gráficos; nil nas outras |
| video(ajustes, nível) | os valores gráficos em vigor, a partir de `s.persist.settings.video` |
| draw_options(s, o, cores) | só em draw.lua; o fundo é do jogo; `cores` aceita também `font`. Área em `o.x`, `o.y`, `o.w` e `o.h` |
| icon(s, ação, x, y, tamanho) | só em draw.lua: a tecla ou o botão daquela ação no aparelho em uso, centrado; devolve a largura |
| key(s, ação) | o mesmo em texto: "Espaço", "A", "L1" |
| save(s, vaga, info) · load(s, vaga) | guarda · devolve o estado inteiro. `s.persist.slots[vaga]` tem a `info`, para listar; load devolve false se a vaga não existe |
| rumble(s, grave, agudo, segundos) | vibra o controle |

Com o palco, o menu ganha a **predefinição gráfica**: `s.persist.settings.video = {preset="media"}`. Os nomes são `minima`, `baixa`, `media`, `alta`, `ultra` e `auto`, o padrão. `auto` começa em Alta e desce um nível quando a janela não chega a 50 quadros por segundo; o nível fica guardado ao lado do progresso, e depois de uma semana a engine tenta um acima. O menu mostra o nível em uso; em `draw.lua`, `adam.auto_level()` devolve o número dele, de 1 a 5. Qualquer campo ao lado de `preset` vale mais que ela: `scale` (0.3 a 2, resolução interna; abaixo de 1, `aa` 3 e 4 recompõem o detalhe no tamanho da tela), `shadows` (0 a 3), `clouds` (1 a 4), `water` (0 a 2), `foliage` (0 a 2), `textures` (0 a 2, só para folhas `.bc7`) `aa` (antisserrilhado: 0 desligado, 1 rápido, 2 SMAA, 3 temporal, 4 temporal + SMAA), `sharp` (nitidez, 0 a 2) e `ao`, `blur`, `bloom`, `rays` e `grain` (true ou false). `aa` guardado como true ou false em saves antigos vale 3 ou 0. Sem escolha, a captura usa Alta.

O progresso e cada vaga mantêm a versão anterior em `.bak`, usada se o arquivo estragar. Para o Steam Cloud, aponte `%APPDATA%/adam/saves` e `~/.local/share/adam/saves`. No Steam Deck, o texto precisa ficar com pelo menos 9 pixels em 1280 × 800: na tela de 960 × 540, use 12 ou mais.

## adam.*: som

| Função | Efeito |
|---|---|
| play(s, "moeda", opções) | toca `assets/moeda.wav` (ou .ogg, .mp3, .flac). Com uma lista, `{"passo1","passo2"}`, sorteia sem repetir o anterior |
| tone(s, hz, opções) | som sintetizado; `wave` é sine, triangle, square, saw ou noise |
| loop(s, id, opções) | o que toca em repetição: música, motor, vento. Fica em `s.loops[id]`; mude os campos a qualquer passo, `nil` para |
| mix(s, grupo, volume ou opções) | um grupo inteiro: `gain`, `muffle` (0 a 1, som abafado) e `echo` (0 a 1, sala). Fica em `s.mix` |
| duck(s, grupo, volume, segundos) | baixa o grupo de repente, como a música num impacto, e volta sozinho |
| hush(s, grupo, fade) | para o grupo, ou tudo |

Opções de `play` e `tone`: `volume` (0 a 1), `pan` (-1 a 1), `pitch`, `vary` (0.1 muda um pouco tom e volume a cada vez), `max` (quantos iguais ao mesmo tempo, 6), `group` ("sfx") e `fade` (segundos); em `tone`, também `duration`, `attack` e `release`.

Opções de `loop`: `key`, `volume`, `pitch`, `pan`, `fade` (0.5), `group` ("music") e `from` (segundo em que a repetição recomeça, para pular a introdução). Para camadas que entram e saem juntas, use arquivos do mesmo tamanho em `layers`:

```lua
adam.loop(s, "musica", {layers={calma=1, percussao=0}, fade=1})
s.loops.musica.layers.percussao = s.chefe and 1 or 0
```

O mesmo som pedido duas vezes no mesmo passo toca uma vez, e a soma de tudo nunca estoura. Laços e grupos moram no estado, então voltam sozinhos depois de um load.

## Desenho

Cores são `0xRRGGBB` e alfa vai de 0 a 1. Onde aparece *tinta*, vale uma cor ou `{from=cor, to=cor, angle=graus}` (90 é de cima para baixo). `pontos` é `{x1,y1, x2,y2, ...}`.

| Função | Desenha |
|---|---|
| box(x,y,w,h, tinta [,alfa]) | retângulo |
| circle(x,y,raio, tinta [,alfa]) | disco |
| ring(x,y,raio, cor [,largura [,alfa]]) | contorno de círculo |
| line(x1,y1,x2,y2, cor [,largura [,alfa]]) | linha |
| polygon(pontos, tinta [,alfa]) | polígono, côncavo ou convexo |
| outline(pontos, cor [,largura [,alfa [,aberto]]]) | contorno ou linha quebrada |
| round_box(x,y,w,h,raio, tinta [,alfa]) | retângulo arredondado |
| round_frame(x,y,w,h,raio, cor [,largura [,alfa]]) | contorno arredondado |
| gradient(x,y,w,h, de, para [,ângulo [,alfa]]) | degradê |
| triangles({x,y,cor, ...} [,alfa]) | lote de até 10 mil triângulos, uma cor por vértice |
| text(x,y, texto, cor [,tamanho ou opções]) | texto UTF-8 |
| image(nome, x,y [,w,h [,opções]]) | PNG ou JPG de assets/, com ou sem extensão |

| Função | Efeito |
|---|---|
| transform(x,y,graus,escala, fn) | desenha `fn` deslocado, girado e ampliado |
| camera(cam, fn [,profundidade]) | desenha `fn` em coordenadas do mundo, com a mesma `cam` de `adam.project`. Profundidade 1 é o plano do jogo; 0.3 fica longe e anda menos, 1.5 passa na frente |
| clip(x,y,w,h, fn) | só aparece o que cair no retângulo |
| blend("add" \| "multiply" \| "normal") | mistura dos próximos desenhos; volta ao normal ao sair do bloco |
| backdrop(id, fn) | fundo parado: desenha uma vez e reaproveita (até 12) |
| measure(texto [,tamanho ou opções]) | largura e altura |
| image_size(nome) · screen() | tamanho da imagem · da tela |

**Texto.** Opções: `size` (pixels, 24), `font` ("sans", "bold" ou um .ttf/.otf de assets/), `align` ("left", "center", "right"), `valign` ("top", "middle", "bottom", "baseline"), `width` (quebra de linha) e `alpha`. As fontes embutidas são Noto Sans e incluem ← ↑ → ↓.

**Imagem.** Acima de 256 MB, as que não aparecem há 10 segundos saem da memória e são relidas se voltarem. Sem `w` e `h` usa o tamanho original; com um só, mantém a proporção. Opções: `alpha`, `tint`, `angle`, `flip`, `src={x,y,w,h}` (recorte), `filter` ("linear" ou "nearest") e `flash` (0 a 1, cobre a imagem de branco ou de `flash_color`) e `palette={{de,para}, ...}` (troca cores exatas; cada paleta guarda uma cópia da imagem).

`box`, `gradient` e `triangles` não têm borda suavizada, para peças vizinhas não mostrarem emenda. As outras formas têm, menos em telas `pixel`.

### Luz e efeitos

| Função | Efeito |
|---|---|
| layer(opções, fn) | desenha `fn` numa camada própria e a põe na tela com os efeitos abaixo |
| light(cor ambiente, fn) | escurece o que já foi desenhado até a cor ambiente, menos onde `fn` põe luz |
| glow(x,y,raio, cor [,alfa [,raio vertical]]) | disco macio: luz dentro de `light`, brilho com `blend("add")`, sombra com preto |
| mesh(nome, pontos, colunas [,opções]) | imagem presa a uma grade de pontos, fileira por fileira: capa, bandeira, planta, água. Opções: `alpha`, `tint`, `src`, `filter` |
| vignette([alfa [,cor]]) | escurece os cantos da tela |

Opções de `layer`: `blur` (raio), `alpha`, `tint`, `blend`, `x` e `y` (deslocamento), `wave={size=, length=, time=}` (faixas que ondulam: calor, água) e `mirror=y` (só aparece abaixo de `y`, refletida). `alpha` vale para o conjunto: peças sobrepostas não se somam.

```lua
local function lamps() for _, p in ipairs(s.lamps) do glow(p.x, p.y, 160, 0xffb060) end end
layer({mirror=400, alpha=0.4, wave={size=3, length=24, time=s.frame/90}}, world) -- reflexo na água
light(0x203050, lamps)                                -- noite, com lampiões
layer({blur=12, blend="add", alpha=0.6}, lamps)       -- brilho em volta deles
blend("multiply") box(0,0,960,540,0xfff0e0) blend("normal") -- esquenta as cores
vignette(0.4)
```

### Palco

Cena de 2D com profundidade, iluminada na placa de vídeo: figuras viradas para a câmera, com mapas de relevo e material, sobre um chão em grade, com sombra, água, nuvens, névoa e acabamento de cinema. A jogabilidade continua no plano `z = 0`. Precisa de `"screen": {"stage": true}`. Há um exemplo curto em [tests/palco.py](https://github.com/0xNicolinux/Adam/blob/main/tests/palco.py).

`stage(opções, fn)` desenha a cena no lugar da tela inteira; o que vier depois, como o HUD, fica por cima. x é para a frente, y para cima e z para a câmera. Cor aceita `0xRRGGBB` ou `{r,g,b}` linear, que pode passar de 1.

| Opção | Campos |
|---|---|
| time | segundos, para vento, ondas e nuvens |
| camera | x, y, z, vx, vy, vz (por segundo), yaw, pitch, roll, focal (na unidade da tela), focus, blur, shutter, `sight={x=,y=,z=,r=}` (quem a câmera segue: as malhas de `solid` que passam na frente se abrem num círculo de raio `r` em volta dele) |
| sun | dir={x,y,z}, color, power, size, disc, clouds (sombra das nuvens), halo, near, far, at (alcance das sombras) |
| sky | a, b (panoramas .hdr de assets/), mix, power, yaw_a, yaw_b, bounce |
| fog · wind | density, drop, start, max, tint · x, z, power |
| water | level, waves, foam, rough, color, absorb |
| far | at, patch, land, land2, ridge, height, snow, water: chão e serras além do relevo, com paralaxe de verdade, para quem voa alto; é pintado junto do céu, então pede `sky`. `at` é a distância em que começam (o relevo próprio precisa chegar até lá), `patch` o tamanho das manchas de `land` e `land2`, `ridge` a cor das serras de `height` metros, `snow` a altura da neve e `water` a parte coberta por lagos |
| clouds | base, top, cover, density, size, tint |
| look | exposure, bloom, rays, grain, vignette, saturation, contrast, sharpen, shadows, lights, wet, quality (0.4 a 1: fração da resolução) |

| Dentro de `fn` | Desenha |
|---|---|
| card(mapa, id, x,y,z [,opções]) | figura de `mapa_mapa.json`: `scale`, `angle`, `flip`, `tint`, `alpha`, `vx vy vz spin` (borrão de movimento), `wind`, `glow`, `base` e `stripe` (cores de pintura), `coat={finish=, design=, roll=}` (junto de `base`: acabamento `satin`, `matte`, `gloss`, `metal`, `chrome`, `rust` ou `pearl`; desenho `plain`, `camo`, `check`, `flame`, `stars`, `stripes` ou `fade`; `roll` é a rolagem do objeto, para o desenho girar com ele), `through` (luz que atravessa folhas), `shadow=false`, `light=k` (imagem que já vem iluminada) e `soft` (borda que se desfaz) |
| puff(x,y,z,raio,cor [,alfa [,brilho [,raio vertical [,semente [,vx,vy]]]]]) | fumaça iluminada ou, com brilho, luz |
| streak(x1,y1,z1,x2,y2,z2,largura,cor [,alfa [,brilho [,largura no fim [,vx,vy]]]]) | risco: cabo, rastro, faísca, raio. `vx` e `vy` valem para o que viaja junto com uma figura, como a chama de um motor: sem eles o efeito conta como parado no mundo e o borrão o arrasta |
| static(chave, fn) | figuras que não mudam, montadas uma vez |
| terrain(chave, fn) | chão: na primeira vez, `fn` devolve `x`, `z`, `h`, `layers`, `weights` e `size` |
| chunk(nome) | `nome.bloco` de assets/: chão e figuras prontos, no formato lido por `Stage::chunk` |
| vortex(x,y,z,altura,raio,cor [,opções]) | redemoinho ou tromba-d’água: coluna de fumaça com volume, traçada por dentro e iluminada pelo sol; figuras e chão a cortam de verdade. Opções: `top` (raio no alto), `skirt` (raio da saia de poeira, 0 tira), `lean_x`, `lean_z` (inclinação), `spin` (voltas por segundo), `density` (por unidade), `alpha`, `seed`, `vx`, `vz` |
| solid(nome) | `nome.malha` de assets/: malha livre com as camadas de chão, para arcos, cavernas e pedras que a figura atravessa de verdade. O formato está em `Stage::solid` |
| preload(nome [,tipo]) | começa a ler, sem travar o quadro, uma folha, um céu (`nome.hdr`), uma malha (`nome.malha`) ou um bloco (`nome.bloco`); com `"terrain"`, uma camada de chão, e com `"image"`, uma imagem de `image()`, com ou sem palco. Repetido a cada quadro, também envia à placa o que já chegou, um por quadro. O bloco seguinte de `chunk` é lido sozinho |

Cada entrada do mapa é `[folha, x, y, w, h, âncora x, âncora y, pixels por unidade, fundo]`. A folha é `folha.png` (cor), `folha_n.png` (normal em RG, profundidade em B, faixa em A) e `folha_m.png` (oclusão, rugosidade, metal, pintura); só a cor é obrigatória. Camadas de chão são `nome.png` e `nome_n.png` de 1024 × 1024.

Com a arte pronta, `python3 tools/folhas.py PASTA/assets --guardar OUTRA_PASTA` troca os PNG por `.bc7`, comprimidos para a placa e já com os tamanhos menores: um quarto da memória de vídeo e abertura mais rápida. Se houver PNG e `.bc7`, vale o PNG. As camadas de chão precisam estar todas no mesmo formato, e uma imagem também usada com `image()` continua em PNG (`--menos NOME`). `--meia REGEX` grava normais e materiais das folhas indicadas com metade da resolução: quase não se nota em figuras que aparecem menores que a folha, e corta um terço do disco.

No `.bloco`, o último byte de cada figura varia a forma: os 4 bits altos mudam a largura e os 4 baixos, a inclinação; zero deixa como está. Assim a mesma árvore não se repete lado a lado.

A captura soma várias amostras do mesmo instante, então o mesmo estado dá a mesma imagem na mesma placa. `--live` captura como a janela, com a história entre quadros, para procurar cintilação.

Cada `layer` custa uma tela inteira: use poucas por quadro e desenhe várias peças em cada uma. `layer` e `light` funcionam dentro de `camera`; `backdrop` não funciona dentro delas. A captura sem janela e a janela usam as mesmas contas, por isso não há shaders livres.

## Vir da 1.0

A 2.0 acrescenta quase tudo sem mexer no que havia. O que mudou de comportamento:

| Na 1.0 | Na 2.0 |
|---|---|
| `adam.mix(s, g, v)` vale até fechar o jogo | fica em `s.mix` e entra no save |
| música com `adam.play(..., {loop=true})` | ainda toca, mas some depois de um load; use `adam.loop` |
| o mesmo som duas vezes no passo soma | toca uma vez; no máximo 6 iguais juntos (`max`) |
| som alto demais distorce | a soma é limitada |
| só o primeiro controle responde sem prefixo | qualquer controle responde; `p1` e `p2` separam |
| campos `s.loops`, `s.mix`, `s.slot`, `s.rumble`, `s.quit`, `s.device` livres | são da engine |
| `screen.pixel` com 60 quadros fixos | movimento suavizado acima de 60 Hz (`"smooth": false` desliga) |
| F5, F6 e F9 no jogo empacotado | só durante o desenvolvimento |
| progresso corrompido recomeça do zero | volta da cópia `.bak` |

Fitas antigas continuam valendo. Um save da 1.0 abre, mas a música só volta na próxima troca de tela.

## Vir da 0.6

A 1.0 é uma reescrita só 2D. O 3D existiu até o commit `6ae984a`. Nos 2D, saves, fitas e o que não está nesta tabela continuam iguais:

| Na 0.6 | Na 1.0 |
|---|---|
| `adam --game pasta --play --restricted` | `adam pasta` (sempre fechado) |
| `studio`, `gfx.*`, `*3`, `adam.pick` | não existem |
| `s.sound = 440` | `adam.tone(s, 440)` |
| mapas `assets` e `wav` na cena | nome do arquivo em assets/ |
| `sprite(chave, x,y,w,h, tinta, ...)` | `image(nome, x,y,w,h, {tint=, src=, angle=, flip=})` |
| `tri(x1,y1,x2,y2,x3,y3, cor)` | `polygon({x1,y1,x2,y2,x3,y3}, cor)` |
| `text(x,y,t,cor, 2)` com fonte de blocos | o quinto argumento é o tamanho em pixels |
| `adam.path` com 0 livre | 0 bloqueia; use `adam.grid(mapa)` |
| `adam.cheapest` | `adam.path` |
| `input.steer`, `axis`, `mouse`, `reset` | `axisX`, `axisY`, `click`, `restart` |
| `"filter":"nearest"`, `"antialias":false` | `"screen":{"w":,"h":,"pixel":true}` |
| `profile_frames` no agente | `profile` |
| sem draw.lua, desenho padrão e inspetor | draw.lua é obrigatório para ver o jogo |
