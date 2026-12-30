# Quem se move: sprites, atores e corpos que caem

As regras mudam a velocidade do corpo. A engine escolhe o movimento, mistura e vira o modelo. Vale igual para um sprite e para um `.glb` com ossos. Duas cenas de prova: [telhado](../../tests/jogos/telhado/game.luau), em 2D, e [patio](../../tests/jogos/patio/game.luau), em 3D.

```lua
local hero = spawn("walker", "look", "actor", {
	shape = "capsule", size = v(0.6, 1.8, 0), model = "hero.glb", actorMoves = "hero.moves.luau",
})
hero.speed = v(5, hero.speed.y, 0)  -- já corre
hero.plays = "attack"               -- faz uma vez; a engine apaga o campo quando acaba
hero.actorFacing = foe.at - hero.at -- olha para lá; zero: para onde anda
hero.limp = true                    -- cai pela física; limpPush soma um tranco
```

## O que ele faz em cada situação: `.moves.luau`

```lua
return {
	ground = { { clip = "idle" }, { clip = "walk", speed = 1.5 }, { clip = "run", speed = 5 } },
	rise = "jump", fall = "fall", land = "land",  -- opcionais
	blend = 0.15, turning = 12,                   -- segundos de uma troca, e a pressa com que se vira
	plays = { attack = { clip = "slash", above = "spine" }, dance = { clip = "dance", loops = true } },
	limbs = {                                     -- só para limp; o primeiro é o do meio do corpo
		{ bone = "hips", tip = "spine", radius = 0.1, mass = 12 },
		{ bone = "thigh.L", tip = "shin.L", radius = 0.07, mass = 9, swing = 1.1, twist = 0.3 },
		{ bone = "shin.L", tip = "foot.L", radius = 0.05, mass = 4, hinge = v(1, 0, 0), least = 0, most = 2.4 },
	},
}
```

- **`speed` é a velocidade em que o pé do movimento não escorrega.** Entre duas, a engine mistura as duas na mesma parte da passada e acerta o ritmo pela distância andada.
- **`above`** faz o movimento só daquele osso para cima: ele golpeia sem parar as pernas.
- **O corpo da física não gira.** Só o modelo se vira, e os pés dele ficam embaixo do corpo. O modelo tem a origem nos pés; um `.glb` olha para +z e um sprite é desenhado para +x.
- Quem precisa de um controle fino usa `motion`, que mistura à mão, e pode somar os dois.

## Sprites: `.sprite.luau`

```lua
return {
	image = "robot.png", relief = "robot_n.png",
	cell = 48,             -- a altura de cada quadro em pontos; cellWidth, se a largura for outra
	tall = 1.92, foot = 3, -- a altura do quadro em metros, e quantos pontos há embaixo dos pés
	clips = { idle = { 0, 0, count = 4, rate = 4 }, run = { 0, 2, count = 8, rate = 16 } },  -- coluna, linha
}
```

Os quadros que não estão em fila vão um a um: `run = { frames = { { 0, 2 }, { 3, 1 } }, rate = 16 }`. `middle` desloca o meio do quadro, em pontos. [tools/sprites3d.py e tools/aseprite.py](../assets.md#sprites) escrevem este arquivo a partir do Blender e do Aseprite.

O nome vai em `look.model`. Por dentro, é um modelo com um retângulo por quadro, e só o do momento é desenhado: a luz, a sombra e o relevo são os mesmos de tudo. Desenhos não se misturam, então vale o de maior peso.

## Escolhas

- **Os campos `actor…` ficam no estado, e a pose não.** Uma foto no meio de uma troca continua dela.
- **O corpo cai da pose em que estava.** Por isso as contas da pose usam seno e arco iguais em todo sistema, e cada pedaço é um corpo comum, com `limb` e `joint`: as regras podem empurrá-lo.
- **Os pedaços do mesmo corpo não batem uns nos outros**: presos tão perto, eles se expulsariam. Nos de outro corpo caído, batem.
- **Quem se levanta fica de pé aos poucos.** Com `limp = false`, o corpo da física volta logo, e a pose sai do chão em `rising` segundos (1, se o arquivo de movimentos não disser): junta os pés embaixo do corpo, apoia as mãos, passa por um joelho no chão e sobe o quadril por último. O pé que pisa primeiro muda de um tombo para outro, e às vezes uma das mãos empurra o joelho. `rising = 0` levanta de uma vez.
- **Sem altura para ficar de pé, ele se arrasta** até o lugar livre mais perto, a no máximo 3 m e sem parede no caminho, e só então se levanta. Sem lugar nenhum, continua caído (`actorLimp`) até haver.
- **Andar de lado ou de costas** acontece quando `actorFacing` manda olhar para um lado e `speed` vai para outro. Os pés vão para onde ele anda e o de trás cruza pela frente do outro; o quadril e as pontas dos pés se viram só em parte, e o tronco continua de frente; passando de uns 100 graus, a passada corre ao contrário.
- **Os pés acham o chão na hora de desenhar.** Um raio embaixo do calcanhar e outro da ponta, em cada pé, dão a altura e a inclinação; o corpo desce até o pé mais baixo. É só aparência: a física e as fotos não mudam.
- **As mãos procuram apoio.** Devagar, uma pousa no corrimão ao lado, entre a cintura e o peito, ou corre pela parede. É só aparência, precisa de `limbs` no arquivo de movimentos e `actorTouch = 0` desliga.
- **Dois sprites no mesmo plano** ficam a milímetros um do outro, sempre na mesma ordem.

## Limites

- Quem se arrasta não engatinha: o corpo caído é puxado pelo quadril e pelo peito, com joelhos e cotovelos dobrando e esticando.
- Os pedaços de um mesmo corpo caído podem se atravessar, como um braço em uma coxa.
- A mão não fecha os dedos em volta do corrimão.
