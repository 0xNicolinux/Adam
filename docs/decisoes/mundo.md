# Mundo

A fase fica em arquivos de texto na pasta do jogo: cenas, mapas de blocos e terrenos. As regras só mandam no que muda. Duas fases de prova são assim: [degraus](../../tests/jogos/degraus/fase.scene.luau), em 2D, e [vale](../../tests/jogos/vale/fase.scene.luau), em 3D.

## Cenas: `.scene.luau`

```lua
return {
	state = { lens = 55, dome = true },  -- opcional: campos do objeto state
	objects = {
		{ "look", "body", called = "hull", model = "box", at = vector.create(0, 1, 0) },
		{ "lamp", "child", called = "light", parent = "hull", localAt = vector.create(0, 1, 0), power = 2 },
		{ "scene", sceneFile = "torch.scene.luau", at = vector.create(4, 0, 0), with = { flame = { power = 5 } } },
	},
}
```

- **Cada objeto é uma tabela:** primeiro os nomes dos componentes, depois os campos. `called` dá um nome a ele. Um campo que aponta para outro objeto, como `parent` ou `from`, recebe esse nome; `"scene"` é o objeto da própria cena.
- **Um objeto pronto para repetir é uma cena.** Ponha outro arquivo com o componente `scene`; `with` muda peças só daquela cópia.
- **`child` prende um objeto a outro.** A cada passo, `at` e `turn` saem dos do pai, com `localAt` e `localTurn`. Destruir o pai leva os filhos. Um corpo `moved` vai até lá com velocidade: leva quem está em cima e empurra o que está na frente, como o convés de um navio ou uma porta que gira. Se o lugar mudar mais de 2 m em um passo, ele pula.
- **`openWithin` divide a fase em pedaços.** A cena só existe com a câmera (`state.eye`) a menos dessa distância, contada até o `at` dela, e fecha 10% além. Fechada, perde o que mudou: o que precisa durar fica em `state` ou fora dela.

```lua
local level = scenes.open("level.scene.luau", { at = v(0, 0, 0) })  -- cria na hora
local door = scenes.find("door", level)                              -- a peça com este nome, ou nil
for _, at in scenes.marks("cave.map.luau", "o") do spawn("coin", { at = at }) end  -- contado do canto do mapa
```

## Mapas de blocos: `.map.luau`

Um desenho feito de letras. O mesmo nome serve em `look.model` e em `body.solid`, com `shape = "mesh"`.

```lua
return {
	image = "blocks.png", relief = "blocks_n.png", cell = 32,  -- 32 pontos por quadrado da imagem
	marks = "o",                                               -- letras que só marcam lugares
	key = {
		["#"] = { 0, 0, joins = true, top = { 7, 0 }, side = { 3, 3 } },  -- coluna e linha na imagem
		["/"] = { 4, 1, ramp = "right" },
		["="] = { 5, 1, shape = "ledge" },
		f = { 5, 0, shape = "none" },
	},
	layers = { { "..f...", ".=/##o", "######" } },
}
```

- **`shape`:** `block`, `ledge` (só segura quem vem de cima) ou `none` (só aparência). `ramp` sobe para `right`, `left`, `far` ou `near`.
- **As lajes são outro corpo:** `solid = "cave.map.luau#ledges"`. Ele já nasce `oneWay`.
- **`joins`** escolhe um entre 16 quadrados, conforme os vizinhos. A conta está em [block_map.hpp](../../src/estado/block_map.hpp). Fora do mapa, vale como bloco igual, menos acima dele, para dois mapas vizinhos emendarem.
- **Com `floor = true`, o mapa é visto de cima:** as linhas vão para longe e as camadas se empilham para o alto. `size` e `depth` são o lado e a espessura em metros.

## Terreno: `.terrain.luau`

```lua
return {
	heights = "hills.png",                 -- preto é 0; branco, a altura de size. Prefira 16 bits por ponto
	size = vector.create(512, 36, 128),    -- metros da imagem inteira
	cut = { 128, 0, 128, 128 },            -- opcional: só um pedaço dela, com até 1024 quadrados de lado
	paint = "paint.png",                   -- opcional: onde pôr as texturas com paint; { "a.png", "b.png" } são duas
	layers = {                             -- até 8, da de baixo à de cima
		{ image = "grass.png", relief = "grass_n.png", scale = 5 },
		{ image = "dirt.png", scale = 4, paint = 1 },               -- 1, 2 e 3: vermelho, verde e azul da pintura; 4 a 6, os da segunda
		{ image = "rock.png", scale = 9, slope = { 34, 46 } },      -- entra de 34 a 46 graus de inclinação
	},
}
```

Também serve em `look.model` e `body.solid`. `above = { 20, 25 }` faz a textura entrar por altura. Dois cortes vizinhos da mesma imagem emendam sem divisa. No paredão, a textura é projetada de lado, sem esticar; ao longe, ela aparece também em escala maior, para a repetição não saltar aos olhos. A borda de uma camada pintada é recortada por ruído: com pintura de um ponto a cada um ou dois metros, ela sairia lisa como um carimbo. Quanto mais larga a passagem na pintura, mais irregular a borda.

**Cavernas:** `caves = { { from, to, radius = 3 }, ... }` abre túneis no terreno, com teto, parede irregular e chão plano. Os pontos são contados do canto dele, em metros; um que saia do morro vira a boca. O corpo, a sombra e os caminhos a pé passam por dentro.

## Mapa e terreno que mudam: `carve`

```lua
local cave = spawn("carve", { carveFile = "cave.map.luau", at = v(0, 0, 0) })  -- no lugar de look e body
carve.set(cave, hit.at - hit.normal * 0.5, ".")   -- tira o bloco deste ponto da cena; com uma letra, põe
if carve.get(cave, at) == "#" then ... end        -- a letra que está lá, ou "."
carve.dig(ground, at, 4, 1.5)                     -- em um terreno: raio e fundura; negativa, levanta
carve.bore(ground, from, to, 3)                   -- e um túnel entre dois pontos, com 3 m de raio
```

O objeto se divide em pedaços de 16 por 16 casas, ou nos mesmos do terreno, e uma mudança só refaz os que ela toca: a imagem, o corpo, as lajes, as sombras e os caminhos. As texturas por inclinação valem também no buraco. Pôr um bloco fora do desenho do arquivo cria os pedaços que faltarem.

**O que mudou fica no nome do pedaço**, em `look.model` e `body.solid`. Por isso a foto da partida leva tudo, e qualquer parte da engine refaz o pedaço só com o nome dele. Uma explosão que troca 27 blocos e cava o chão levou cerca de 0,5 ms de processador, sem a imagem.

## Escolhas

- **Cena é Luau, não JSON:** o arquivo aceita comentário, `vector` e conta, e roda na mesma caixa fechada das regras.
- **Abrir e fechar pedaços faz parte da partida.** Depende só de `state.eye`, então replay e foto continuam idênticos. O carregamento em segundo plano só adianta a leitura: quem precisa de algo que não está pronto espera, e o resultado é o mesmo.
- **O que as regras citam também é adiantado.** Ao abrir o jogo, os nomes de arquivo entre aspas em `game.luau`, e no que ele pede com `require`, são lidos em outras threads: modelos, imagens, corpos, sons curtos, shaders e até 8 cenas. As imagens das telas `.rml` pedem o nome `panel`: `panel = "ui/*.png"`, até 128 MB abertos. Os shaders vão na frente e já chegam com os pipelines prontos: sem isso, o primeiro uso de cada um parava o jogo por até 0,7 s.
- **A leitura começa antes da abertura**, a 1,25 vez `openWithin` mais 15 m. Outras threads leem, montam e preparam; a placa recebe até 16 MB por quadro.
- **Os blocos não são fundidos em retângulos maiores na física.** Com os mesmos cantos dos dois lados da emenda, ninguém tropeça nela.
- **O terreno usa a grade de alturas do Jolt**, cortada na mesma diagonal da malha desenhada.
- **Quem é destruído em `start` sai antes da foto do quadro 0.** Antes, a foto o guardava como vivo, e a partida continuada se separava da original.

## Provado nos testes

- As duas fases têm replay idêntico com 1 e 8 threads e continuando de fotos tiradas no caminho (`tests/fisica.py`).
- Com pedaços abrindo e fechando, a imagem é a mesma de quando tudo está aberto, a menos de 2 níveis em 255, em 12 quadros em volta das aberturas (`tests/mundo.py`).
- No vale, o maior quadro ao passar de um pedaço ao outro levou 0,78 ms de processador, com mediana de 0,38 ms, em um Linux com SSD. Sem adiantar a leitura, a abertura custava 4,1 ms.
- Mudar uma cena, um mapa ou uma imagem com o jogo aberto refaz só o que depende do arquivo (`tests/recarga.py`).

## Limites

- **`openWithin` precisa ser escolhido com cuidado.** Um morro coberto de neblina ainda recorta o céu azul: no vale, 260 m deixavam um surgir, e 330 m não.
- Um filho com corpo `fixed` ou `dynamic` é posto no lugar sem velocidade: para levar gente, use `moved`.
- Com `carve.dig`, o terreno vai até 20 m para baixo e 18 m para cima de onde estava. Mais fundo que isso, use `carve.bore`: até 256 túneis em cada pedaço, de 0,5 a 60 m de raio.
- Um mapa em `carve` cresce para todos os lados, até 60 camadas e um milhão de casas de distância.
- A troca vale a partir do passo seguinte, como a de qualquer corpo. Quem dormia em cima acorda.
- Um nome de arquivo que as regras montam durante a partida só é lido na hora.
