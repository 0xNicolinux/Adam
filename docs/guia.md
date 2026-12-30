# Guia: o primeiro jogo

Um jogo pequeno do começo ao fim: um personagem anda por um pátio, junta três moedas e ganha. Ele passa por tudo o que quase todo jogo usa. O teste `guia` da engine monta o jogo com os arquivos desta página e o joga, então eles funcionam como estão.

## 1. Criar

```sh
adam --new ../moedas
adam ../moedas            # abre a janela; F1 mostra o que há no mundo
```

Um jogo é uma pasta de arquivos de texto. Com a janela aberta, salvar um arquivo muda o jogo na hora, sem recomeçar a partida, mesmo o `components.luau`: um campo novo começa com o valor inicial. F5 recomeça a partida.

| Arquivo | O que tem |
|---|---|
| `components.luau` | o que muda durante a partida |
| `game.luau` | as regras: `start`, uma vez, e `step`, 60 vezes por segundo |
| `controls.luau` | o nome de cada ação e os botões dela |
| `*.scene.luau` | o que há na fase |
| `*.rml`, `*.rcss` | telas, parecidas com HTML e CSS |
| `tapes/*.jsonl` | partidas gravadas que provam que o jogo funciona |

**No editor:** a Adam escreve os tipos do seu jogo em `.adam/types.d.lua` sempre que ele abre ou passa por `--check`. Um projeto novo já vem pronto para o VS Code com a extensão [Luau Language Server](https://github.com/JohnnyMorganz/luau-lsp): ela completa campos, componentes, funções e ações, e aponta um nome errado antes de jogar. Anote `step = function(input: Input)` para ter as ações, e o primeiro parâmetro de uma função sua como `coin: Entity`.

## 2. O estado

Um objeto é um número com componentes, e um componente é um grupo de campos. A engine já traz dezenas, como `look`, que aparece, e `body`, que é sólido: veja [todos os campos](campos.md). Os do seu jogo ficam aqui, com o valor inicial de cada um:

**`components.luau`**

```lua
return {
	-- state é um objeto que sempre existe: o placar, a fase, quem é o herói.
	state = { hero = entity, coins = 0, won = false },
	-- E este marca as moedas.
	coin = { worth = 1 },
}
```

O nome de um campo é único no jogo inteiro: `coin.worth` se lê direto como `objeto.worth`. **Tudo o que muda fica no estado.** Uma variável solta em `game.luau` não entra na foto da partida, e `--check` reprova.

## 3. Os botões

**`controls.luau`**

```lua
return {
	-- Um eixo, de -1 a 1.
	steer = { minus = { "Left", "A" }, plus = { "Right", "D" }, axis = { "pad:leftx" } },
	push = { minus = { "Up", "W" }, plus = { "Down", "S" }, axis = { "pad:lefty" } },
	-- Um botão: vale enquanto está apertado.
	jump = { "Space", "pad:a" },
}
```

As regras só conhecem o nome da ação. Assim, quem joga pode trocar os botões, e uma fita joga sem teclado.

## 4. A fase

**`yard.scene.luau`**

```lua
local v = vector.create
return {
	objects = {
		{ "look", "body", kind = "fixed", model = "box", size = v(16, 1, 12), scale = v(16, 1, 12), at = v(0, -0.5, 0), tint = v(0.3, 0.42, 0.3) },
		{ "look", "body", called = "wall", kind = "fixed", model = "box", size = v(0.6, 2, 5), scale = v(0.6, 2, 5), at = v(2.5, 1, -1), tint = v(0.55, 0.4, 0.32) },
		{ "look", "body", "coin", kind = "fixed", ghost = true, model = "ring", at = v(-3, 0.6, 0), size = v(0.8, 0.8, 0.8), tint = v(1, 0.7, 0.15), metal = 1, gloss = 0.8 },
		{ "look", "body", "coin", kind = "fixed", ghost = true, model = "ring", at = v(0, 0.6, -3), size = v(0.8, 0.8, 0.8), tint = v(1, 0.7, 0.15), metal = 1, gloss = 0.8 },
		{ "look", "body", "coin", kind = "fixed", ghost = true, model = "ring", at = v(5, 0.6, -1), size = v(0.8, 0.8, 0.8), tint = v(1, 0.7, 0.15), metal = 1, gloss = 0.8 },
	},
}
```

Cada linha é um objeto: primeiro os componentes, depois os campos. `ghost` percebe o toque sem barrar. As medidas são em metros, e y é para cima.

**As formas prontas,** com `scale = v(1, 1, 1)` e o centro em `at`:

| `model` | Tamanho | Posição |
|---|---|---|
| `box`, `sphere` | 1 m | |
| `cylinder` | 1 m de largura e 1 m de altura | de pé, em y |
| `capsule` | 1 m de largura e 3 m de altura | de pé, em y |
| `ring` | 1 m de largura | de pé, com o furo para z |
| `sprite`, `cloth` | 1 m | de pé, virado para +z |
| `ramp` | 1 m | sobe para +x |

**A frente é +z.** Para virar alguém para onde anda: `hero.turn = v(0, math.atan2(speed.x, speed.z), 0)`.

**Para montar algo de várias formas,** prenda as partes com `child`. `localAt` é em metros, visto do pai, e gira com ele, mas não segue o `scale` dele:

```lua
spawn("look", "child", { parent = state.hero, localAt = v(0, 0.7, 0.3), model = "sphere", scale = v(0.2, 0.2, 0.2) })
```

**As cores** de `tint` são em luz, e não em sRGB: `#E98B7A` escrito direto como `v(0.91, 0.55, 0.48)` sai pálido. Eleve cada parte a 2,2: `v(0.91 ^ 2.2, 0.55 ^ 2.2, 0.48 ^ 2.2)`.

Em 2D, use sprites: `{ "look", image = "coin.png" }`. Mapas de blocos e terrenos estão em [mundo](decisoes/mundo.md).

## 5. As regras

**`game.luau`**

```lua
--!strict
local v = vector.create

return {
	start = function()
		scenes.open("yard.scene.luau", { at = v(0, 0, 0) })
		state.hero = spawn("walker", "look", {
			at = v(-6, 1, 3), shape = "capsule", size = v(0.7, 1.7, 0), mass = 70,
			model = "capsule", scale = v(0.7, 1.7, 0.7), tint = v(0.2, 0.4, 0.75),
		})
		state.filming = spawn("camera", { cameraStyle = "side", filmed = state.hero, filmBack = 13, filmPitch = 0.75 })
		state.sunFrom, state.dome = v(-0.5, 0.8, 0.4), true
		spawn("panel", { document = "hud.rml" })
	end,

	step = function(input)
		local hero = state.hero
		-- A gravidade cuida de speed.y; as regras só o mudam no pulo.
		local up = hero.speed.y
		if input.jump and hero.grounded then up = 5 end
		hero.speed = v((input.steer or 0) * 4, up, (input.push or 0) * 4)

		for _, coin in each("coin") do
			coin.turn = v(0, frame() / 30, 0)
		end
		-- Quem começou a se tocar no passo anterior.
		for _, hit in hits() do
			local coin = if hit.first == hero then hit.second else hit.first
			if (hit.first == hero or hit.second == hero) and coin:has("coin") then
				state.coins += coin.worth
				coin:destroy()
			end
		end
		state.won = state.coins == 3
	end,
}
```

As funções estão na [referência](api.md). Um erro diz o arquivo e a linha, e a janela espera você consertar.

## 6. A tela

**`hud.rml`**

```html
<rml>
<head>
	<style>
		#coins { position: absolute; left: 40dp; top: 30dp; font-size: 40dp; color: #fff; }
		#won { position: absolute; top: 40%; width: 100%; text-align: center; font-size: 90dp; color: #ffd15c; }
	</style>
</head>
<body data-model="game">
	<div id="coins">{{ state.coins }} de 3</div>
	<div id="won" data-if="state.won">Você ganhou!</div>
</body>
</rml>
```

`data-if` e `{{ }}` aceitam contas, comparações, `&&`, `||`, `!` e `a ? b : c`. Um `div` já ocupa a linha inteira, como em uma página.

A tela só lê o estado. Um botão pede uma ação às regras com `data-event-click="send('play')"`, que chega como `input.play`.

## 7. Provar

Uma fita é uma partida escrita. `steps` são passos de 1/60 de segundo, e `expect` é o que precisa valer naquele ponto:

**`tapes/win.jsonl`**

```json
{"steps":70,"input":{"steer":0.75,"push":-0.75}}
{"steps":30,"input":{"steer":0.5}}
{"expect":{"state.coins":1}}
{"steps":68,"input":{"steer":0.5,"push":-1}}
{"steps":60,"input":{"steer":0.7}}
{"expect":{"state.coins":2,"state.won":false}}
{"steps":66,"input":{"steer":0.35,"push":1}}
{"expect":{"state.won":true}}
```

```sh
adam ../moedas --check --shots build/moedas
```

Ele joga a fita, confere cada `expect`, repete a segunda metade a partir de uma foto e grava três imagens. **Abra as imagens:** o código de saída não diz se o jogo está bonito.

Para descobrir quanto andar, jogue por texto, um pedido por linha:

```sh
adam ../moedas --agent
{"steps":70,"input":{"steer":0.75,"push":-0.75},"get":["state.hero.at","state.coins"]}
{"steps":300,"input":{"steer":1},"until":{"state.coins":2},"shot":"build/a.png"}
{"list":"coin"}
```

O resto do que ele aceita está em [ferramentas](decisoes/ferramentas.md).

## 8. Entregar

```sh
adam ../moedas --pack ../entrega --name "Moedas"
```

## Para onde ir

| Quero | Leia |
|---|---|
| sprites, modelos com ossos, animação, corpos que caem | [movimento](decisoes/movimento.md) |
| corpos, juntas, buscas, personagem que anda | [física](decisoes/fisica.md) |
| temporizadores, câmeras, inimigos que acham o caminho | [regras](decisoes/regras.md) |
| luz, neblina, água, partículas, shaders | [imagem](decisoes/imagem.md) |
| menus, línguas, campo de texto, legendas | [interface](decisoes/interface.md) |
| música, eco, som com lugar | [som](decisoes/som.md) |
| o que a engine não faz | [direção de arte](direcao-de-arte.md#o-que-ela-não-faz) |
| a sintaxe de regras, telas e shaders | [Luau](https://luau.org), [RmlUi](https://mikke89.github.io/RmlUiDoc/) e [Slang](https://shader-slang.org) |
