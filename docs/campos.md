# Todos os campos

Gerado por `python3 scripts/campos.py` dos comentários do código; não edite aqui.

`spawn("look", "body", { image = "a.png" })` cria um objeto com esses componentes, e cada campo se lê direto nele: `objeto.image`. Ângulos em radianos, distâncias em metros e tempos em segundos, salvo onde diz outra coisa. Os componentes marcados com **state** já existem em `state`: escreva `state.eye`.

- **Lugar, cenas e pais:** [place](#place), [child](#child), [scene](#scene), [carve](#carve), [chunk](#chunk), [piece](#piece)
- **Corpos e movimento:** [joint](#joint), [buoy](#buoy), [body](#body), [walker](#walker), [ferry](#ferry), [travel](#travel), [physics](#physics-state)
- **Aparência, água, câmera e luz:** [look](#look), [lamp](#lamp), [fog](#fog), [decal](#decal), [emitter](#emitter), [motion](#motion), [posture](#posture), [actor](#actor), [limb](#limb), [reach](#reach), [pool](#pool), [waterRing](#waterring), [wave](#wave), [swell](#swell), [wake](#wake), [hull](#hull), [camera](#camera), [filming](#filming-state), [view](#view-state), [grade](#grade-state), [sky](#sky-state), [mist](#mist-state), [screenLook](#screenlook-state), [shade](#shade-state)
- **Som, telas, tempo e opções:** [options](#options-state), [system](#system-state), [sound](#sound), [panel](#panel), [caption](#caption), [still](#still), [timer](#timer), [hearing](#hearing-state)

## Lugar, cenas e pais

### `place`

| Campo | Começa em | O que é |
|---|---|---|
| `at` | `vetor 0, 0, 0` | o meio dele, em metros; y é para cima |
| `turn` | `vetor 0, 0, 0` | eixo do giro, com o ângulo no comprimento; em 2D, só z |

### `child`

Preso a outro objeto: a cada passo, at e turn saem dos do pai. Se o pai for destruído, ele vai junto. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `parent` | `nenhum objeto` | vazio: solto, fica onde está |
| `localAt` | `vetor 0, 0, 0` | onde ele fica, visto do pai |
| `localTurn` | `vetor 0, 0, 0` | e o giro dele em relação ao do pai |
| `childPlaced` | `false` | Já esteve no lugar: daí em diante, um corpo moved vai até ele andando. Quem escreve é a engine. |

### `scene`

Um arquivo de cena no mundo, em at e com turn: a fase, um pedaço dela ou um objeto pronto. As peças são criadas no fim do passo em que ele nasce; scenes.open as cria na hora. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `sceneFile` | `""` | arquivo .scene.luau da pasta do jogo |
| `openWithin` | `0` | Só existe com a câmera a menos desta distância, em metros; um pouco além, ela fecha e as peças somem. O que precisa durar fica fora dela. 0 = sempre aberta. |
| `opened` | `false` | quem escreve é a engine |

### `carve`

Um mapa de blocos ou um terreno que as regras podem mudar, com carve.set e carve.dig. Já traz a aparência, o corpo e as lajes; o canto dele fica em at. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `carveFile` | `""` | .map.luau ou .terrain.luau |
| `carveGroup` | `""` | o group dos corpos dele |
| `carveFriction` | `0.5` |  |
| `carveOpen` | `false` | quem escreve é a engine |

### `chunk`

Um pedaço de um carve. A engine cria, muda e apaga. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `chunkOf` | `nenhum objeto` |  |
| `chunkName` | `""` | o arquivo, o lugar e tudo o que já mudou nele |
| `chunkFrom` | `vetor 0, 0, 0` |  |
| `chunkLedges` | `false` |  |

### `piece`

Todo objeto que veio de uma cena tem este.

| Campo | Começa em | O que é |
|---|---|---|
| `ofScene` | `nenhum objeto` |  |
| `called` | `""` | o nome dele no arquivo |
| `sceneOrder` | `0` | que linha da lista do arquivo o criou, contando de 1 |

## Corpos e movimento

### `joint`

Prende dois corpos. Pinos e eixos ficam no espaço de cada um, e os dois deixam de colidir entre si.

| Campo | Começa em | O que é |
|---|---|---|
| `from` | `nenhum objeto` |  |
| `to` | `nenhum objeto` |  |
| `link` | `"ball"` | ball; hinge gira só no eixo; cone é a articulação de um corpo; weld os une, com a mesma orientação; slide corre no eixo; rope só não deixa afastar mais que slack. |
| `fromPin` | `vetor 0, 0, 0` | onde se prende em from, visto do meio dele |
| `toPin` | `vetor 0, 0, 0` | e em to |
| `fromAxis` | `vetor 0, 1, 0` |  |
| `toAxis` | `vetor 0, 1, 0` |  |
| `fromSide` | `vetor 0, 0, 0` | De que lado o giro é zero, atravessado no eixo: hinge abre swing para cada lado de onde os dois coincidem. Zero: a engine escolhe, e os corpos começam alinhados. |
| `toSide` | `vetor 0, 0, 0` |  |
| `swing` | `3` | abertura máxima do cone, ou do hinge para cada lado |
| `twist` | `3` | torção máxima do cone, para cada lado |
| `slack` | `1` | comprimento da corda, ou quanto o slide corre para cada lado |
| `bend` | `vetor 0, 0, 0` | pose que o motor busca, como em turn; no hinge, só z; no slide, x em metros |
| `strength` | `0` | torque máximo do motor, ou força no slide; 0 desliga |
| `stiffness` | `4` | pressa com que o motor chega a bend |

### `buoy`

Boia em pool e no mar de wave: a água empurra cada parte molhada, então ele sobe, vira e desce a onda. Em quem tem walker, e no que é fixed ou moved, só mede buoyWet; nadar é das regras. Traz junto `body`.

| Campo | Começa em | O que é |
|---|---|---|
| `buoyRest` | `0.5` | quanto do corpo fica dentro d'água, parado; acima de 1, afunda |
| `buoyDrag` | `1` | quanto a água o segura e a correnteza o leva |
| `buoyWaves` | `1` | força dos anéis que ele faz em pool ao cair, balançar e passar; 0 = nenhum |
| `buoyLeak` | `0` | casco furado: quanto dele enche por segundo, todo na água; fora dela, escorre |
| `buoyFull` | `0` | quanto já encheu, de 0 a 1; as regras o esvaziam escrevendo 0 |
| `buoyWet` | `0` | quem escreve é a engine: quanto dele está na água, de 0 a 1 |
| `buoyRing` | `-1` | e o segundo do último anel que ele fez |

### `body`

Metros, quilos, segundos e radianos. Mudar qualquer campo vale no passo seguinte. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `speed` | `vetor 0, 0, 0` | metros por segundo |
| `spin` | `vetor 0, 0, 0` | giro por segundo, em volta deste eixo |
| `kind` | `"dynamic"` | dynamic; fixed não se move; moved segue só a própria speed |
| `shape` | `"box"` | box; sphere (size.x); capsule e cylinder (size.x por size.y, de pé); ramp, uma caixa cortada que sobe para +x; hull, o modelo de solid com os vãos preenchidos; mesh, o modelo como ele é, que não cai nem é empurrado. |
| `size` | `vetor 1, 1, 1` | medidas de fora a fora; em hull e mesh, multiplica o modelo |
| `solid` | `""` | arquivo .glb de hull e mesh |
| `mass` | `1` | em quilos |
| `friction` | `0.5` | de 0, gelo, a 1, borracha |
| `bounce` | `0` | de 0, não quica, a 1, volta com a mesma força |
| `flat` | `false` | 2D: anda em x e y e gira em z |
| `ghost` | `false` | percebe toques, mas não empurra |
| `oneWay` | `false` | só segura quem vem de cima. As lajes de um mapa, #ledges, já são assim |
| `group` | `""` | nome de um grupo, como "enemy" |
| `ignores` | `""` | grupos que ele atravessa sem tocar, separados por espaço |

### `walker`

Um personagem que anda: sobe degrau e rampa, desliza na parede e vai com a plataforma em que pisa. As regras escrevem speed a cada passo, e a gravidade entra sozinha. Em cima de algo que anda, speed é em relação a ele. Depois do passo, speed diz quanto ele andou de verdade: contra uma parede, zero. turn é das regras, kind e bounce não contam, e at continua sendo o meio do corpo. Traz junto `body`.

| Campo | Começa em | O que é |
|---|---|---|
| `stepUp` | `0.3` | altura do degrau que ele sobe sem pular, em metros |
| `maxSlope` | `50` | inclinação máxima em que para de pé, em graus |
| `pushForce` | `100` | força máxima com que empurra corpos, em newtons |
| `fallScale` | `1` | quanto da gravidade ele sente |
| `grounded` | `false` | *(a engine escreve)* |
| `groundNormal` | `vetor 0, 0, 0` | para onde o chão olha *(a engine escreve)* |
| `ground` | `nenhum objeto` | em que corpo ele pisa *(a engine escreve)* |
| `offGround` | `0` | há quantos segundos está sem chão *(a engine escreve)* |

### `ferry`

Uma plataforma, barca ou elevador que vai e volta sozinho entre onde nasceu e ferryTo, com quem estiver em cima. Pede kind = "moved". Quem tem travel espera por ela, embarca e desce do outro lado. Traz junto `body`.

| Campo | Começa em | O que é |
|---|---|---|
| `ferryTo` | `vetor 0, 0, 0` | a outra ponta, no meio do corpo |
| `ferrySpeed` | `2` | metros por segundo |
| `ferryRest` | `2` | quanto fica parada em cada ponta, em segundos |
| `ferryGoing` | `true` | falso: para onde está, e ninguém conta com ela |
| `ferryBack` | `false` | está voltando *(a engine escreve)* |
| `ferryRested` | `0` | há quantos segundos está parada na ponta *(a engine escreve)* |
| `ferryHome` | `vetor 0, 0, 0` | a primeira ponta *(a engine escreve)* |
| `ferrySet` | `false` | *(a engine escreve)* |

### `travel`

Vai sozinho até um lugar, em volta do que não se move, e escreve speed por conta própria. Com walker, anda, salta, se deixa cair e pega ferry; sem ele, voa: em 3D, ou pelo plano 2D com flat. Traz junto `body`.

| Campo | Começa em | O que é |
|---|---|---|
| `goAfter` | `nenhum objeto` | atrás de quem; vazio: até goTo |
| `goTo` | `vetor 0, 0, 0` | um lugar no chão |
| `going` | `true` | falso: as regras voltam a mandar em speed |
| `goSpeed` | `3` | metros por segundo |
| `goNear` | `0.3` | para a esta distância do destino, em metros; de goAfter, contada entre os corpos |
| `goJump` | `0` | até que altura salta; 0 = não salta |
| `goDrop` | `1` | de que altura aceita se deixar cair |
| `goDone` | `false` | chegou *(a engine escreve)* |
| `goBlocked` | `false` | não há caminho até lá: vai só até onde dá *(a engine escreve)* |
| `goNext` | `vetor 0, 0, 0` | a próxima parada, no chão *(a engine escreve)* |
| `goLeap` | `0` | *(a engine escreve)* |
| `goFlight` | `0` | *(a engine escreve)* |
| `goFerry` | `nenhum objeto` | a plataforma que espera ou em que está *(a engine escreve)* |
| `goAboard` | `false` | *(a engine escreve)* |
| `goYield` | `nenhum objeto` | a quem dá passagem em um lugar estreito *(a engine escreve)* |
| `goNook` | `vetor 0, 0, 0` | e onde espera ele passar *(a engine escreve)* |
| `goWait` | `0` | *(a engine escreve)* |

### `physics` (state)

Fica no objeto state.

| Campo | Começa em | O que é |
|---|---|---|
| `gravity` | `vetor 0, -9.81, 0` |  |

## Aparência, água, câmera e luz

### `look`

Sprite e malha são a mesma coisa: um sprite é um plano na cena, com a mesma luz e sombra. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `model` | `"sprite"` | sprite, cloth (dividido, para dobrar), box, sphere, ring, cylinder, capsule, ramp ou um arquivo: .glb, .sprite.luau, .map.luau ou .terrain.luau |
| `image` | `""` | PNG na pasta do jogo; vazio é branco, ou a imagem do .glb |
| `relief` | `""` | PNG com a direção da superfície em cada ponto (normal map) |
| `finish` | `""` | PNG do acabamento, como no glTF: verde é o quanto é fosco, e azul, metal |
| `gloss` | `-1` | de 0, fosco, a 1, espelho; -1 é o do .glb |
| `metal` | `-1` | de 0 a 1: o metal só tem reflexo, da cor dele; -1 é o do .glb |
| `scale` | `vetor 1, 1, 1` | em metros |
| `tint` | `vetor 1, 1, 1` | cor que multiplica a da imagem |
| `glow` | `0` | quanto brilha sozinho |
| `opacity` | `1` | menos que 1 deixa ver através |
| `shadow` | `true` | faz sombra; chuva, faísca e luz não precisam, e sem isso custam menos |
| `stains` | `true` | as marcas (decal) pegam nele; em quem segue ossos, nunca |
| `softEdge` | `false` | a imagem tem partes meio transparentes; sem isto, cada ponto aparece ou some |
| `coarse` | `false` | de quem deixa ver através: calculado em um quarto dos pontos e ampliado sem vazar nos contornos. Para nuvem, fumaça e o que mais não tem linha fina |
| `shader` | `""` | um .slang do jogo com surface() ou bend(); veja shaders/custom.slang |
| `shaderImage` | `""` | PNG que só ele lê, em spot.extra: uma máscara de pintura, por exemplo |
| `dials` | `vetor 0, 0, 0` | números que ele lê |
| `dialTint` | `vetor 1, 1, 1` | uma cor que ele lê |

### `lamp`

Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `light` | `vetor 1, 1, 1` | cor |
| `power` | `10` | força |
| `reach` | `10` | até onde ilumina, em metros |

### `fog`

Um pedaço de neblina, em uma caixa que gira com turn. Soma-se à da cena inteira. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `fogSize` | `vetor 4, 2, 4` | em metros |
| `fogSight` | `3` | como mistSight |
| `fogEdge` | `0.6` | de 0, borda dura, a 1, some desde o meio |
| `fogColor` | `vetor 1, 1, 1` |  |

### `decal`

Uma marca nas superfícies que estão dentro da caixa dela: sangue, rachadura, poça, pegada. Olha para onde um sprite olharia; no chão, turn = vector.create(-math.pi / 2, 0, 0). Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `decalImage` | `""` | PNG; vazio é uma mancha redonda |
| `decalRelief` | `""` | PNG com a direção da superfície |
| `decalSize` | `vetor 1, 1, 0.5` | largura, altura e até que fundura ela pega, em metros |
| `decalTint` | `vetor 1, 1, 1` |  |
| `decalShow` | `1` | de 0, invisível, a 1 |
| `decalGloss` | `-1` | de 0, fosco, a 1, espelho; -1 deixa o que está embaixo |
| `decalMetal` | `-1` |  |
| `decalLayer` | `0` | a maior fica por cima |

### `emitter`

Solta partículas. Cada uma é uma conta sobre o tempo da partida: a foto não precisa guardá-las. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `emitRate` | `20` | por segundo |
| `lifetime` | `1` | de cada uma, em segundos |
| `emitFrom` | `0` | de que segundo da partida |
| `emitUntil` | `0` | até qual; 0 = sem fim. As últimas ainda vivem lifetime |
| `launch` | `vetor 0, 1, 0` | velocidade ao nascer; gira com turn |
| `scatter` | `vetor 0.5, 0.5, 0.5` | quanto ela varia para cada lado |
| `birthArea` | `vetor 0, 0, 0` | tamanho da caixa em que nascem |
| `drift` | `vetor 0, 0, 0` | velocidade do próprio emissor, se ele anda |
| `veer` | `vetor 0, 0, 0` | e para onde ele vira: o eixo, vezes radianos por segundo |
| `pull` | `0` | para baixo, em m/s²; negativo sobe |
| `airDrag` | `0` | quanto o ar as segura |
| `ricochet` | `-1` | -1 = atravessam tudo; de 0, param onde batem, a 1, quicam sem perder força |
| `sizeStart` | `0.1` | tamanho ao nascer, em metros |
| `sizeEnd` | `0.1` | e ao sumir |
| `colorStart` | `vetor 1, 1, 1` |  |
| `colorEnd` | `vetor 1, 1, 1` |  |
| `density` | `1` | de 0, invisível, a 1 |
| `emitGlow` | `0` | quanto brilham sozinhas |
| `additive` | `0` | 1 soma luz sem tapar o fundo: fogo e faísca |
| `whirl` | `0` | giro, em radianos por segundo, para um lado ou outro |
| `stretch` | `0` | vira um risco: quantos segundos do voo ele mostra |
| `emitImage` | `""` | PNG; vazio é uma bolinha de borda macia |

### `motion`

Um movimento do modelo de figure, .glb ou .sprite.luau. Vários para o mesmo objeto se misturam pelos pesos.

| Campo | Começa em | O que é |
|---|---|---|
| `figure` | `nenhum objeto` | quem se move |
| `clip` | `""` | o nome dele no arquivo |
| `moment` | `0` | em que segundo dele; quem conta são as regras |
| `weight` | `1` | em relação aos outros |
| `loops` | `false` | depois do fim, volta ao começo |

### `posture`

O corpo de quem segue ossos, por cima dos movimentos.

| Campo | Começa em | O que é |
|---|---|---|
| `lean` | `vetor 0, 0, 0` | deita o corpo inteiro por cima dos pés, que não saem do lugar: eixo e ângulo |
| `gaze` | `vetor 0, 0, 0` | para onde a cabeça olha, na cena |
| `heed` | `0` | quanto ela obedece a gaze, de 0 a 1 |

### `actor`

Quem anda: a engine escolhe e mistura os movimentos pela velocidade do corpo e pelo chão, vira o modelo para onde ele vai e põe os pés dele embaixo do corpo. Serve a um .glb e a um .sprite.luau. Traz junto `look`.

| Campo | Começa em | O que é |
|---|---|---|
| `actorMoves` | `""` | o arquivo .moves.luau |
| `plays` | `""` | um dos plays dele; a engine o apaga quando termina |
| `playTime` | `0` | em que segundo dele está |
| `actorTouch` | `1` | Quanto as mãos procuram um corrimão ou a parede ao lado dele, de 0 a 1. Pede limbs no arquivo. |
| `actorFacing` | `vetor 0, 0, 0` | para onde se vira; zero: para onde anda |
| `limp` | `false` | Solta o corpo: ele cai pela física, com os limbs do arquivo, a partir da pose em que está. De volta a falso, levanta-se em rising segundos onde está. Sem altura para ficar de pé, arrasta-se até o lugar livre mais perto; sem nenhum, continua caído até haver. |
| `limpPush` | `vetor 0, 0, 0` | velocidade que o tranco soma, mais no alto do corpo |
| `actorLimp` | `false` | *(a engine escreve)* |
| `actorRise` | `0` | quanto falta para acabar de se levantar, de 1 a 0 *(a engine escreve)* |
| `actorGhost` | `false` | *(a engine escreve)* |
| `actorSpot` | `vetor 0, 0, 0` | para onde ele se arrasta antes de se levantar *(a engine escreve)* |
| `actorCrawls` | `false` | e se está fazendo isso *(a engine escreve)* |
| `actorGesture` | `0` | de que jeito se levanta, de 0 a 3 *(a engine escreve)* |
| `actorYaw` | `0` | para onde o modelo está virado *(a engine escreve)* |
| `actorSide` | `0` | em 2D, e para que lado vai ficar *(a engine escreve)* |
| `actorPace` | `0` | metros por segundo, sem trancos *(a engine escreve)* |
| `actorSlant` | `0` | quanto as pernas andam de lado, em relação a para onde ele olha *(a engine escreve)* |
| `actorBack` | `false` | anda de costas *(a engine escreve)* |
| `actorStride` | `0` | em que parte da passada está, de 0 a 1 *(a engine escreve)* |
| `actorAir` | `0` | quanto aparece o movimento do ar, de 0 a 1 *(a engine escreve)* |
| `actorFall` | `0` | e, nele, quanto é queda e não subida *(a engine escreve)* |
| `actorAirTime` | `0` | segundos fora do chão *(a engine escreve)* |
| `actorLand` | `-1` | segundos desde o pouso; -1: já passou *(a engine escreve)* |
| `actorDoing` | `""` | *(a engine escreve)* |
| `actorPlay` | `0` | quanto aparece o que ele faz, de 0 a 1 *(a engine escreve)* |
| `actorWas` | `""` | *(a engine escreve)* |
| `actorWasTime` | `0` | *(a engine escreve)* |
| `actorWasPlay` | `0` | *(a engine escreve)* |
| `actorReady` | `false` | *(a engine escreve)* |

### `limb`

Um pedaço de um corpo caído. A engine cria e apaga; as regras podem empurrá-lo como a qualquer corpo. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `limbOf` | `nenhum objeto` |  |
| `limbIndex` | `0` |  |

### `reach`

Leva a ponta de um braço ou de uma perna de reacher a um lugar da cena.

| Campo | Começa em | O que é |
|---|---|---|
| `reacher` | `nenhum objeto` | de quem é o braço |
| `limb` | `""` | o osso da ponta, como a mão |
| `goal` | `vetor 0, 0, 0` | o lugar, na cena |
| `grip` | `1` | de 0, a pose, a 1, o lugar |

### `pool`

Água parada ou de rio: uma caixa cheia, de cima ou de lado. at é o meio da face de cima. O que estiver dentro, como o chão de um lago, dá a forma das margens. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `poolSize` | `vetor 6, 1.5, 6` | largura, fundura e comprimento |
| `poolColor` | `vetor 0.05, 0.3, 0.33` |  |
| `poolClear` | `3` | em quantos metros a cor dela toma conta |
| `poolWaves` | `0.04` | altura das ondas, em metros; 0 = um espelho |
| `poolWaveSize` | `1.5` | comprimento da maior; acima de 8, é água aberta: reflete o que a tela mostra, com raios só rente a ela, e o vento a enruga |
| `poolWind` | `vetor 0, 0, 0` | para onde elas vão; zero: a água só balança |
| `poolFlow` | `vetor 0, 0, 0` | correnteza, em metros por segundo |
| `poolFoam` | `0.12` | espuma onde a água é mais rasa que isto |

### `waterRing`

Um anel que se abre na água em que at está, como o de uma gota. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `ringFrom` | `0` | em que segundo da partida nasce; ele some sozinho da imagem em 5 s |
| `ringHeight` | `0.06` | em metros |
| `ringBy` | `nenhum objeto` | quem boia e o fez: este a engine cria e apaga sozinha |

### `wave`

Uma onda do mar, que quebra ao longo de x e anda para +z. O corte dela está em wave.luau. turn.y gira o mar inteiro em volta da origem da cena, e todas as ondas têm o mesmo; cabem 8, uma atrás da outra. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `waveAge` | `0` | idade da quebra no lugar do objeto: a linha de wave.luau, contada do 0 |
| `waveSize` | `1` | multiplica o corte inteiro: a mesma onda, menor ou maior |
| `peel` | `0.2` | quanto a idade cai por metro em +x: a quebra corre para lá |
| `peelRagged` | `0` | quanto a idade varia de um trecho a outro: uns fecham de repente, outros demoram |
| `travel` | `0` | metros por segundo que as regras a fazem andar: a espuma e quem boia contam com isto |
| `aging` | `0` | e quanto a idade sobe por segundo: o borrifo e quem boia também |
| `deepWater` | `vetor 0.004, 0.09, 0.2` |  |
| `shallowWater` | `vetor 0.03, 0.5, 0.5` |  |
| `seabed` | `6` | a que profundidade está o fundo, em volta da onda |
| `clarity` | `2.5` | metros de água até a cor de shallowWater virar a de deepWater |

### `swell`

Uma ondulação que cruza o mar por baixo das ondas, em outro rumo. Vale na cena inteira; cabem 4.

| Campo | Começa em | O que é |
|---|---|---|
| `swellHigh` | `0.4` | da cava à crista, em metros |
| `swellLong` | `14` | de uma crista a outra; ela anda mais depressa quanto mais comprida |
| `swellTurn` | `1.2` | o rumo, em radianos: 0 vai para +z, como as ondas |

### `wake`

Um ponto do rastro que algo deixou na água. Os do mesmo trail se ligam, do mais novo ao mais velho.

| Campo | Começa em | O que é |
|---|---|---|
| `trail` | `0` | número do rastro |
| `mark` | `vetor 0, 0, 0` | x e skin, o quarto valor de waves.at; o z não conta |
| `breadth` | `0.3` | meia largura, em metros, ao nascer; ela cresce com o tempo |
| `froth` | `1` | espuma, de 0 a 1; com 0, o rastro se interrompe |
| `wakeTime` | `0` | segundos desde que foi deixado; quem conta e apaga são as regras |

### `hull`

Algo que boia, como uma prancha ou um barco: a água cede sob ele e espuma em volta. Só aparência. O comprimento segue o eixo x do objeto, a largura o z, e o fundo fica em y = -hullDeep. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `hullLong` | `1.8` |  |
| `hullWide` | `0.5` |  |
| `hullDeep` | `0.06` |  |
| `hullFroth` | `0` | de 0, parado, a 1 |

### `camera`

Segue filmed. A que filma agora é a de state.filming; as outras esperam. Traz junto `place`.

| Campo | Começa em | O que é |
|---|---|---|
| `cameraStyle` | `"side"` | side acompanha de um lado fixo; behind fica atrás de quem anda e chega mais perto quando há uma parede no caminho; still não sai do lugar e só vira para olhar. |
| `filmed` | `nenhum objeto` | quem ela segue |
| `filmOffset` | `vetor 0, 1, 0` | o ponto que ela olha, contado do meio de filmed |
| `filmBack` | `12` | a que distância dele, em metros; 0 vê pelos olhos dele |
| `filmYaw` | `0` | de que lado: 0 olha para -z. Em radianos |
| `filmPitch` | `0` | de que altura: positivo olha para baixo |
| `filmSwing` | `0` | behind: a pressa com que volta para trás de quem anda |
| `filmLag` | `0.15` | quanto demora a alcançá-lo, em segundos |
| `filmLead` | `0` | quantos segundos olha adiante, no rumo da velocidade |
| `filmRoom` | `vetor 0, 0, 0` | quanto ele anda sem ela se mexer: largura, altura e fundo |
| `filmMin` | `vetor 0, 0, 0` | o ponto olhado não sai daqui; iguais = sem limite |
| `filmMax` | `vetor 0, 0, 0` |  |
| `filmLens` | `40` | como em lens |
| `filmSpan` | `10` | como em span |
| `filmFocus` | `vetor 0, 0, 0` | *(a engine escreve)* |
| `filmNear` | `0` | *(a engine escreve)* |
| `filmHigh` | `0` | a altura em que filmed estava *(a engine escreve)* |
| `filmStood` | `false` | e se tinha chão *(a engine escreve)* |
| `filmStep` | `0` | quanto do último degrau falta subir ou descer *(a engine escreve)* |
| `filmReady` | `false` | *(a engine escreve)* |

### `filming` (state)

Fica no objeto state.

| Campo | Começa em | O que é |
|---|---|---|
| `filming` | `nenhum objeto` | a câmera que filma; vazio: as regras escrevem eye e toward |
| `filmBlend` | `0.6` | quantos segundos leva a troca de uma para outra; 0 corta |
| `shake` | `0` | tremor, de 0 a 1; passa sozinho |
| `shakeSize` | `0.4` | quantos metros ela treme com 1 |
| `shakeFade` | `0.6` | em quantos segundos passa |
| `filmWas` | `nenhum objeto` | *(a engine escreve)* |
| `blendLeft` | `0` | *(a engine escreve)* |
| `blendEye` | `vetor 0, 0, 0` | *(a engine escreve)* |
| `blendToward` | `vetor 0, 0, 0` | *(a engine escreve)* |
| `blendLens` | `0` | *(a engine escreve)* |
| `blendSpan` | `0` | *(a engine escreve)* |

### `view` (state)

O que vale para a cena inteira: fica no objeto state.

| Campo | Começa em | O que é |
|---|---|---|
| `eye` | `vetor 0, 0, 10` | onde está a câmera |
| `toward` | `vetor 0, 0, 0` | e o ponto que ela olha |
| `tilt` | `0` | quantos graus ela se inclina para a direita, como a cabeça em uma curva |
| `nextEye` | `vetor 0, 0, 0` | Para onde a câmera vai saltar: as cenas perto daqui são carregadas antes do corte, e ele não trava. Zero: não vai saltar. |
| `lens` | `40` | abertura vertical em graus; 0 = sem perspectiva, para 2D |
| `span` | `10` | sem perspectiva: altura visível, em metros |
| `exposure` | `1` | claridade da imagem inteira |
| `antialias` | `true` | falso só em pixel art puro, em que cada degrau é de propósito |
| `pixelRows` | `0` | pixel art puro: quantas linhas a tela tem; cada ponto vira um quadrado |
| `focusBlur` | `0` | desfoque de lente ao longe, em parte da altura da tela; 0,01 já aparece |
| `focusAt` | `0` | distância nítida, em metros; 0 = a do ponto toward |
| `motionBlur` | `0` | que parte de um passo o obturador fica aberto: 0,5 é a do cinema; 0 = parado |
| `sceneStill` | `false` | A cena para na última imagem, e só as telas continuam: atrás de um menu desfocado, a placa descansa. Os primeiros quadros ainda são desenhados, para a imagem assentar. |

### `grade` (state)

O acabamento da imagem: cada cena pode ter o seu.

| Campo | Começa em | O que é |
|---|---|---|
| `bloom` | `0.04` | quanto da luz forte se espalha em volta, de 0 a 1 |
| `adaptation` | `0` | quanto o olho se acostuma ao claro e ao escuro: 0, nada; 1, por inteiro |
| `contrast` | `1.25` | 1 = como saiu da luz |
| `saturation` | `1.3` | 0 = preto e branco |
| `warmth` | `0` | de -1, azulada, a 1, alaranjada |
| `vignette` | `0` | quanto os cantos escurecem, de 0 a 1 |
| `grain` | `0` | grão de filme, de 0 a 1 |
| `shadowTint` | `vetor 1, 1, 1` | multiplica a cor das partes escuras da imagem |
| `lightTint` | `vetor 1, 1, 1` | e a das claras |

### `sky` (state)

| Campo | Começa em | O que é |
|---|---|---|
| `sunFrom` | `vetor 0.4, 1, 0.6` | direção de onde vem o sol |
| `sunLight` | `vetor 2, 1.9, 1.7` | cor e força dele; zero: não há |
| `sunDisc` | `1` | quanto do disco dele se vê: 0 = atrás das nuvens |
| `skyLight` | `vetor 0.25, 0.3, 0.4` | luz que vem de cima |
| `groundLight` | `vetor 0.12, 0.1, 0.08` | e a que volta do chão |
| `backdrop` | `vetor 0.2, 0.3, 0.45` | cor do fundo |
| `dome` | `false` | céu aberto: backdrop vira a cor do horizonte |
| `zenith` | `vetor 0.05, 0.2, 0.55` | e esta, a do alto |
| `clouds` | `0.4` | de 0, limpo, a 1, coberto |
| `haze` | `0` | em quantos metros o ar cobre quase dois terços do que está atrás; 0 = ar limpo |
| `skyPhoto` | `""` | PNG do céu em volta, no lugar das nuvens e das cores acima; pede dome. A largura é a volta inteira, com -z no meio, e ela desce do alto até onde a altura der: metade da largura mostra o céu e o chão. |
| `skyPhotoTurn` | `0` | giro em volta de y, em radianos |
| `skyPhotoNext` | `""` | outro céu, para passar de um ao outro |
| `skyPhotoNextTurn` | `0` |  |
| `skyPhotoMix` | `0` | quanto dele aparece, de 0 a 1 |
| `skyPhotoPower` | `1` | multiplica a luz da foto |
| `skyAround` | `""` | A luz do céu em volta, de um .hdr (HDRI) que mostra a volta inteira, do alto ao chão: toma o lugar de skyLight no ambiente e nos reflexos, e o de backdrop no ar ao longe. O sol dela é cortado, porque ele é sunLight. O giro e a mistura são os das fotos. |
| `skyAroundNext` | `""` |  |
| `skyAroundPower` | `1` | multiplica essa luz |
| `hazeStart` | `0` | até esta distância, em metros, o ar é limpo |
| `hazeDrop` | `0` | quanto ele rala por metro de altura; 0,007 é um vale com névoa |
| `hazeMost` | `1` | o máximo que ele cobre, de 0 a 1 |
| `hazeTint` | `vetor 1, 1, 1` | multiplica a cor que ele tira de skyAround |
| `hazeGlow` | `0` | quanto ele clareia em volta do sol |
| `worldRadius` | `0` | O horizonte: o raio do planeta, em metros; 0 = plano. Só no desenho: o que está longe da câmera baixa, o mar termina em uma linha curva, e a física continua plana. 40000 já se nota a cem metros de altura. |
| `sunRays` | `0` | raios de sol entre as coisas, na imagem; de 0 a 1 |
| `cloudThick` | `0` | Nuvens com volume, que a câmera atravessa. quanto elas apagam por metro; 0 = não há, 0,03 já é uma nuvem |
| `cloudBase` | `250` | de que altura |
| `cloudTop` | `400` | até que altura, em metros |
| `cloudCover` | `0.45` | quanto do céu elas cobrem, de 0 a 1 |
| `cloudSize` | `1` | multiplica o tamanho delas |
| `cloudTint` | `vetor 1, 1, 1` | a cor delas |
| `cloudWind` | `vetor 1.4, 0, 0.4` | em metros por segundo |
| `cloudShadow` | `0` | quanto elas escurecem o chão ao passar, de 0 a 1 |

### `mist` (state)

A neblina com volume: o sol e as lâmpadas desenham feixes nela, e as coisas fazem sombra.

| Campo | Começa em | O que é |
|---|---|---|
| `mistSight` | `0` | em quantos metros ela cobre quase dois terços do que está atrás; 0 = não há |
| `mistColor` | `vetor 1, 1, 1` |  |
| `mistTop` | `1000` | até que altura ela vai |
| `mistFade` | `2` | e em quantos metros some, até lá |
| `mistForward` | `0.5` | de 0 a 0,9: quanto ela brilha mais para quem olha para o sol |
| `mistPatches` | `0` | de 0, lisa, a 1, em tufos |
| `mistPatchSize` | `6` | tamanho dos tufos, em metros |
| `mistWind` | `vetor 0.3, 0, 0` | e a velocidade deles |

### `screenLook` (state)

O acabamento que o jogo escreveu, por cima da imagem pronta e por baixo da interface.

| Campo | Começa em | O que é |
|---|---|---|
| `screenShader` | `""` | um .slang com screen() |
| `screenDials` | `vetor 0, 0, 0` | números e |
| `screenTint` | `vetor 1, 1, 1` | cor que ele lê |

### `shade` (state)

Como as coisas tapam a luz umas das outras de perto.

| Campo | Começa em | O que é |
|---|---|---|
| `occlusion` | `1` | quanto os cantos e as frestas escurecem, de 0 a 1 |
| `occlusionReach` | `0.5` | até que distância algo os tapa, em metros |
| `contactShadow` | `0.12` | sombra fina no pé das coisas: até onde procurar, em metros |
| `rebound` | `1` | De 0 a 1, quanto a luz rebate nas coisas e leva a cor delas adiante, e quanto o céu só ilumina o que o vê. Com 0, skyLight e groundLight chegam a todo lugar, até dentro de uma caverna. |

## Som, telas, tempo e opções

### `options` (state)

As opções de quem joga. Ficam guardadas entre uma partida e outra, com o componente kept do jogo.

| Campo | Começa em | O que é |
|---|---|---|
| `language` | `""` | como "pt"; vazio: o do sistema |
| `volume` | `1` | o geral, de 0 a 1; os outros multiplicam |
| `musicVolume` | `1` |  |
| `effectsVolume` | `1` |  |
| `voiceVolume` | `1` |  |
| `evenSound` | `false` | aproxima os sons baixos dos altos, para jogar de noite |
| `textSize` | `1` | tamanho da letra da interface |
| `captions` | `false` | legendas |
| `fullscreen` | `false` |  |
| `vibration` | `1` | quanto do tremor pedido chega ao controle |
| `graphics` | `"auto"` | A predefinição gráfica: auto, minimum, low, medium, high ou ultra. auto começa em high e desce até a placa dar conta. |
| `graphicsScale` | `-1` | O que a pessoa mudou à mão, por cima da predefinição. -1: o que ela diz. lado da imagem calculada, de 0.5 a 1 |
| `graphicsShadows` | `-1` | de 0 a 3 |
| `graphicsClouds` | `-1` | de 0 a 3 |
| `graphicsReflections` | `-1` | 0 = do que está na tela, 1 = com os raios da placa |
| `graphicsLight` | `-1` | 0 = só a direta, 1 = sombra nos cantos, 2 = também a rebatida |
| `graphicsMotion` | `-1` | desfoque de movimento, 0 ou 1 |
| `graphicsBloom` | `-1` | 0 ou 1 |
| `graphicsGrain` | `-1` | 0 ou 1 |
| `graphicsShafts` | `-1` | raios de sol no ar, 0 ou 1 |
| `verticalSync` | `true` | espera a tela: sem ela, a imagem pode rasgar |
| `frameLimit` | `0` | quadros por segundo; 0 = sem limite. auto mira nele, ou em 60 |
| `frameMeter` | `false` | mostra os quadros por segundo no canto |

### `system` (state)

| Campo | Começa em | O que é |
|---|---|---|
| `rumble` | `0` | tremor do controle, de 0 a 1, enquanto estiver assim |
| `rumbleFine` | `-1` | o motor fino, de zumbido; -1: igual a rumble, que então é só o pesado |
| `rumbleTriggers` | `0` | o dos gatilhos, nos controles que o têm |
| `rebind` | `""` | ação que espera um botão novo; quando ele vem, input.rebound é true |
| `mouseHeld` | `false` | O ponteiro some e fica preso na janela, para olhar em volta com mouse:x e mouse:y. Uma tela com grabs o solta enquanto estiver aberta. |
| `quit` | `false` | fecha o jogo |
| `hitPause` | `0` | pausa de impacto: o mundo para por tantos segundos, até 2, e a câmera ainda treme |
| `hitPauseTaps` | `""` | o que foi apertado na pausa, para as regras verem depois dela *(a engine escreve)* |

### `sound`

Um som que dura enquanto o objeto existir: música, ambiente, motor. Para um som solto, use play(). Com place e earshot, ele vem de onde o objeto está.

| Campo | Começa em | O que é |
|---|---|---|
| `audio` | `""` | arquivo .wav, .flac ou .mp3 da pasta do jogo |
| `channel` | `"effects"` | effects, music ou voice: cada um tem seu volume em options |
| `loudness` | `1` | de 0 a 1 |
| `pitch` | `1` | 2 é uma oitava acima, e o dobro da velocidade |
| `repeats` | `true` | volta ao começo quando acaba |
| `fade` | `0.1` | segundos para entrar, sair e mudar de volume |
| `muffle` | `0` | de 0 a 1: perde o agudo, como atrás de uma parede |
| `echo` | `0` | quanto dele vai para o eco de hearing |
| `earshot` | `0` | até onde se ouve, em metros; 0 = igual em todo lugar |
| `bar` | `0` | música: entra e sai só na divisa do compasso, deste tanto de segundos |

### `panel`

Um documento da interface na tela enquanto o objeto existir.

| Campo | Começa em | O que é |
|---|---|---|
| `document` | `""` | arquivo .rml da pasta do jogo |
| `layer` | `0` | os maiores ficam na frente |
| `grabs` | `false` | recebe setas, confirmar e ponteiro, que deixam de chegar às regras |

### `caption`

Uma legenda: uma fala, ou um som que importa, como "[porta range]". Aparece se a opção captions estiver ligada, e some sozinha.

| Campo | Começa em | O que é |
|---|---|---|
| `says` | `""` | o texto, ou a chave dele em texts/ |
| `saidBy` | `""` | quem fala, se for alguém |
| `saysLeft` | `3` | quantos segundos faltam |

### `still`

Uma foto da cena, sem as telas, tirada quando o objeto nasce e guardada enquanto ele existir. Uma tela a mostra com <img src="still:nome"/>. Ela não vai para o estado: quem continua uma partida guardada tira outra, do que estiver à vista.

| Campo | Começa em | O que é |
|---|---|---|
| `still` | `""` | o nome dela |
| `stillKept` | `false` | Também vai para a pasta de quem joga, no lugar da que tinha esse nome. <img src="kept:nome"/> a mostra a partir daí, sem o objeto, também na próxima vez que o jogo abrir. |

### `timer`

O que after() e every() criam. Destruí-lo cancela; se o objeto de timerOn sumir, ele some junto.

| Campo | Começa em | O que é |
|---|---|---|
| `timerCalls` | `""` | o nome da função, na tabela calls das regras |
| `timerLeft` | `0` | quantos segundos faltam |
| `timerEvery` | `0` | de quantos em quantos se repete; 0 = uma vez só |
| `timerOn` | `nenhum objeto` | o objeto que ela recebe |

### `hearing` (state)

| Campo | Começa em | O que é |
|---|---|---|
| `roomEcho` | `0` | eco do lugar em que se está, de 0 a 1 |
| `roomLength` | `1.2` | quantos segundos ele leva para sumir |
| `roomMuffle` | `0` | abafa tudo menos a música, como debaixo da água |
