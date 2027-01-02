# Referência das regras

O que `game.luau` pode chamar. Os componentes e campos estão em [campos.md](campos.md), e um jogo inteiro explicado passo a passo, no [guia](guia.md).

## O arquivo de regras

```lua
return {
	start = function() end,               -- uma vez, quando a partida começa
	step = function(input) end,           -- 60 vezes por segundo
	calls = { open = function(door) end } -- o que after e every chamam pelo nome
}
```

- `input.jump` é `true` enquanto o botão estiver apertado. Um eixo, com `minus`, `plus` ou `axis`, vai de -1 a 1. O que não está em uso pode faltar: escreva `(input.steer or 0)`.
- Para agir só no toque, guarde o passo anterior no estado: `local tap = input.fire and not state.fireWas; state.fireWas = input.fire == true`.
- O que uma tela pede com `send('play')` chega como `input.play`, por um passo só.
- Um passo dura 1/60 de segundo. A ordem é: regras, física, câmera.

## Objetos

| Função | O que faz |
|---|---|
| `spawn("look", "body", { at = v(0, 1, 0) })` | cria um objeto com esses componentes e devolve-o |
| `each("coin", "place")` | os que têm todos eles, para `for _, coin in each("coin") do`. É uma cópia: pode criar e destruir no meio |
| `coin.worth`, `coin.at = v(1, 2, 3)` | lê e escreve um campo. Um nome errado ou um tipo errado é erro |
| `coin:has("body")` | se tem o componente |
| `coin:add("travel")`, `coin:remove("travel")` | põe e tira um componente com a partida andando |
| `coin:destroy()` | sai no fim do passo; até lá, os laços ainda o veem |
| `coin:alive()` | se ainda existe. Confira antes de usar um objeto guardado em um campo |
| `state` | o objeto que existe do começo ao fim: placar, câmera, céu, opções |
| `entity` | em `components.luau`, o valor inicial de um campo que aponta para outro objeto. Nas regras, `entity` é o vazio: `state.target = entity` |

## Tempo e sorte

| Função | O que faz |
|---|---|
| `frame()` | quantos passos já houve |
| `random()` | de 0 a 1. `random(1, 6)` dá um inteiro, com os dois incluídos |
| `after(1.5, "open", door)` | daqui a 1,5 s, chama `calls.open(door)`. Devolve um objeto: destruí-lo cancela |
| `every(2, "spawn")` | o mesmo, de 2 em 2 segundos |

## Física

Tudo em [fisica.md](decisoes/fisica.md) e [regras.md](decisoes/regras.md#caminhos).

| Função | O que faz |
|---|---|
| `hits()` | os toques que começaram no passo anterior: `first`, `second`, `at` e `impact` |
| `physics.cast(from, to, opções)` | o primeiro corpo no caminho, com `entity`, `at`, `normal` e `distance`, ou `nil` |
| `physics.castAll(from, to, opções)` | todos, do mais perto ao mais longe |
| `physics.touching(at, { radius = 2 })` | quem toca a bola; com `size` e `turn`, a caixa |
| `physics.way(from, to, { radius = 0.3 })` | os pontos de um caminho a pé, e se ele chega lá |

As opções são `radius`, `skip` (um objeto), `group` e `ghosts`.

## Cenas

Tudo em [mundo.md](decisoes/mundo.md).

| Função | O que faz |
|---|---|
| `scenes.open("yard.scene.luau", { at = v(0, 0, 0) })` | cria as peças na hora e devolve a cena |
| `scenes.find("door", level)` | a peça com esse `called`, ou `nil` |
| `scenes.marks("cave.map.luau", "o")` | onde o mapa tem essa letra |
| `carve.set(map, at, "#")` | troca o bloco deste ponto da cena; `"."` o tira. O objeto tem [`carve`](decisoes/mundo.md#mapa-e-terreno-que-mudam-carve) |
| `carve.get(map, at)` | a letra do bloco que está lá, ou `"."` |
| `carve.dig(ground, at, radius, depth)` | afunda o terreno em volta deste ponto; negativo o levanta |
| `carve.bore(ground, from, to, radius)` | abre um túnel no terreno, de um ponto a outro |

## Som e água

| Função | O que faz |
|---|---|
| `play("hit.wav", { loudness = 0.5, at = foe.at, earshot = 20 })` | um som solto. Aceita também `pitch`, `muffle`, `echo` e `channel`. Para música e motor, use o componente `sound` |
| `waves.at(wave, u, x)` | um ponto do mar que quebra: posição, direção, espuma e `skin` |
| `waves.near(wave, point)` | o `u` do ponto da água mais perto, e o `x` dele ao longo da crista |
| `waves.over(wave, point)` | quantos metros até o teto do tubo, ou `nil` |
| `waves.depth(point)` | quantos metros abaixo da água o ponto está, em `pool` ou no mar; negativo acima dela, `nil` onde não há. Depois, para onde ela olha e a velocidade dela |

## Luau

- Há `math`, `string`, `table`, `vector`, `buffer`, `bit32` e `utf8`. `print` escreve no terminal.
- `require("contas")` devolve a tabela de `contas.luau`, só para leitura.
- Não há `os`, `math.random`, corrotinas nem variáveis globais: guardariam ou trariam algo que a foto da partida não vê.
- Um laço sem fim para com erro, sempre no mesmo ponto.

## Os arquivos de um jogo

| Arquivo | Onde está explicado |
|---|---|
| `controls.luau` e os nomes dos botões | [abaixo](#botões) |
| `*.scene.luau`, `*.map.luau`, `*.terrain.luau` | [mundo](decisoes/mundo.md) |
| `*.sprite.luau`, `*.moves.luau`, `.glb` | [movimento](decisoes/movimento.md) |
| `*.slang` | [imagem](decisoes/imagem.md) e [custom.slang](../src/render/shaders/custom.slang) |
| `*.rml`, `*.rcss`, `texts/pt.luau` | [interface](decisoes/interface.md) |
| `wave.luau` | [onda](decisoes/onda.md) |
| `tapes/*.jsonl` | [ferramentas](decisoes/ferramentas.md) |

### Botões

| Aparelho | Nomes |
|---|---|
| Teclado | os do SDL, como `"A"`, `"Space"`, `"Return"`, `"Escape"`, `"Left"`, `"Left Shift"` |
| Controle | `"pad:a"`, `"pad:b"`, `"pad:x"`, `"pad:y"`, `"pad:start"`, `"pad:dpleft"`, `"pad:leftshoulder"`. Eixos: `"pad:leftx"`, `"pad:righty"`, `"pad:righttrigger"`; com `-` ou `+` no fim, só um lado |
| Mouse | `"mouse:left"`, `"mouse:right"`, `"mouse:wheelup"`, `"mouse:wheeldown"`. Eixos: `"mouse:x"` e `"mouse:y"`, com `state.mouseHeld` ligado |

O que as regras escrevem em `state` e muda o que quem joga sente: `shake` treme a câmera, `rumble` treme o controle (`rumbleFine` separa o motor leve, e `rumbleTriggers` é o dos gatilhos), `mouseHeld` prende o ponteiro, `rebind` pede um botão novo para uma ação e `quit` fecha o jogo.

### O que fica de uma partida para a outra

`options`, com volume, língua e tamanho da letra, e o componente `kept`, se o jogo o declarar em `components.luau`. Os dois ficam em `state`:

```lua
return { kept = { best = 0, level = 1 } }  -- state.best e state.level continuam na próxima vez
```

Uma foto do jogo também fica: `spawn("still", { still = "campeao", stillKept = true })` fotografa a cena sem as telas, e `<img src="kept:campeao"/>` a mostra a partir daí, em qualquer partida. Serve para a miniatura de um progresso guardado e para um álbum.
