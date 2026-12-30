# Física

O [Jolt](dep-jolt.md) simula o 3D e o 2D. Um corpo com `flat = true` anda só em x e y e gira só em z, e convive com os outros na mesma cena. O Box2D não volta: a pilha 2D ficou mais firme que a 3D.

## Como se usa

Todo jogo já tem quatro componentes: `body`, `walker`, `joint` e, no objeto `state`, `physics`, com a gravidade. Os campos estão em [components.cpp](../../src/fisica/components.cpp).

```lua
spawn("body", { at = vector.create(0, 3, 0), shape = "sphere", size = vector.create(0.5, 0, 0), bounce = 0.4 })
for _, hit in hits() do print(hit.first, hit.second, hit.at, hit.impact) end
```

- **O script manda, a física responde.** Escrever em `at`, `speed` ou em qualquer outro campo vale no mesmo passo. Depois dele, `at`, `turn`, `speed` e `spin` trazem o resultado.
- **`hits()`** devolve os toques que começaram no passo anterior, sempre na mesma ordem.
- **Dois corpos presos por uma junta não colidem entre si.** Há seis: pino (`ball`), dobradiça (`hinge`), articulação (`cone`), solda (`weld`), trilho (`slide`) e corda (`rope`).
- **Valor impossível é erro**, com o nome do campo: tamanho zero, massa zero, `NaN`, posição além de 1.000 km.

### Formas

`box`, `sphere`, `capsule`, `cylinder` e `ramp` vêm prontas, e as cinco têm um modelo de mesmo nome para `look`. `hull` e `mesh` leem o `.glb` de `solid`: o casco tapa os vãos e pode cair; a malha segue o modelo como ele é, mas só serve ao que não cai, e só barra pelo lado da frente dos triângulos. `mesh` também aceita [mapa de blocos e terreno](mundo.md). Mudar o arquivo com o jogo aberto refaz o corpo.

### Quem bate em quem

`group` dá um nome ao corpo e `ignores` lista os grupos que ele atravessa. Basta um dos dois ignorar o outro. Com `oneWay`, o corpo só segura quem vem de cima. `ghost` percebe toques sem empurrar.

### Buscas

```lua
local hit = physics.cast(from, to, { radius = 0.3, skip = me, group = "wall" })  -- o primeiro no caminho, ou nil
if hit then print(hit.entity, hit.at, hit.normal, hit.distance) end
local all = physics.castAll(from, to)                      -- todos, do mais perto ao mais longe
local near = physics.touching(at, { radius = 2 })          -- quem toca a bola; com size e turn, a caixa
```

As opções são `radius`, `skip`, `group` e `ghosts`, que inclui os corpos `ghost`. As buscas veem a cena como o passo anterior a deixou, não o que as regras acabaram de escrever. A exceção é `start`, que vê o que já criou. `physics.way` acha um caminho andando, e está em [regras.md](regras.md).

### O que boia

`buoy` faz um corpo boiar em [`pool`](imagem.md) e no [mar](onda.md). A água empurra cada parte molhada, para fora da superfície: ele sobe até deixar dentro d'água a parte pedida em `buoyRest`, desvira, vai com a correnteza e desce a onda. A massa só conta nas batidas.

```lua
local crate = spawn("buoy", "look", { model = "box", at = v(0, 2, 0), buoyRest = 0.4 })
if crate.buoyWet > 0 and state.dry then spawn("waterRing", { at = crate.at, ringFrom = frame() / 60 }) end
local deep, normal, flow = waves.depth(hero.at)  -- para nadar: quantos metros abaixo da água ele está
```

Em quem tem `walker`, ela só mede `buoyWet`: nadar é das regras.

### O personagem que anda

`walker` faz de um corpo alguém que anda: sobe degrau (`stepUp`) e rampa (`maxSlope`), desce sem voar, desliza na parede, empurra (`pushForce`) e vai com a plataforma em que pisa.

```lua
local hero = spawn("walker", { shape = "capsule", size = vector.create(0.6, 1.8, 0), mass = 70 })
hero.speed = vector.create(4, if hero.grounded and input.jump then 6 else hero.speed.y, 0)
```

As regras escrevem `speed` a cada passo, e a gravidade entra sozinha. Depois do passo, `speed` diz quanto ele andou de fato, em relação ao chão em que pisa: contra uma parede, zero. A engine escreve `grounded`, `ground`, `groundNormal` e `offGround`.

## Escolhas

- **O mundo do Jolt não é refeito a cada passo.** Só o que mudou nas colunas vai para ele.
- **O número de cada corpo vem do objeto**, e as juntas têm a prioridade do objeto. Assim, o mundo refeito a partir de uma foto resolve tudo na mesma ordem.
- **A foto leva a memória do Jolt:** contatos, forças acumuladas e quem está dormindo. Só com as colunas, a partida continuada se separaria da original.
- **Cada passo de 1/60 s é resolvido em dois.** Com um só, a pilha 3D que nunca dorme balançou 53 cm no topo em 60 s; com dois, 5 cm. A simulação custa cerca do dobro.
- **Nada atravessa parede por ir depressa.** O Jolt varre o caminho de cada corpo que cai ou é empurrado.
- **O personagem usa o `CharacterVirtual` do Jolt, com um passo nosso.** No chão, ele é levantado na altura de um degrau, anda e pousa. O modo pronto do Jolt perdia velocidade em cada quina de escada e saltava 2 cm na emenda de dois blocos.
- **Quem boia é medido em oito pontos,** e a bola, no meio. As alturas são as que a placa desenha: `estado/pool.cpp` repete as contas de `shaders/pool.slang`, e um teste põe bolinhas a 4 cm da superfície, dos dois lados. A água também freia: muito para cima e para baixo, pouco para os lados.
- **Um `hull` conta pelo volume dele:** a proa fina empurra menos que a popa larga. As outras formas contam pela caixa em volta.
- **Quem cai, balança ou passa em `pool` faz anéis,** que são objetos `waterRing` da partida: a água desenhada e a que empurra os outros são a mesma. `buoyWaves = 0` os desliga; há até 64 de uma vez.
- **`buoyLeak` fura o casco:** ele enche enquanto está na água, pesa mais e afunda; fora dela, escorre.
- **Os pedaços de um corpo caído já vêm com `buoy`,** quase todo afundado.
- **Empate em busca fica com o objeto mais antigo**, para o replay não depender da ordem interna do Jolt.
- **Seno, exponencial e parentes** vêm da [openlibm](dep-openlibm.md), na engine e no script. Em C++, código que afeta a partida usa `base/math.hpp`, não `std::sin`.

## Provado nos testes

- Pilhas de 10 caixas, em 2D e 3D, de pé por 60 s sem poder dormir: o jogo mexe na gravidade em todo quadro.
- Bonecos articulados com motor, porta, elevador e bolas, criados e destruídos no meio: o resultado é o mesmo com 1 e 8 threads. Cada um dos 601 quadros, aberto em outro processo, continua idêntico por 120 quadros.
- O percurso de [tests/jogos/percurso](../../tests/jogos/percurso/game.luau): dois personagens, um em 3D e outro em 2D, passam por escada, rampas, caixa, bola na corda, barca, elevador e laje de mão única até uma parede. É idêntico com 1 e 8 threads e a partir de cada um dos 601 primeiros quadros, que vão até o alto da segunda rampa.
- 27 cenas curtas do personagem em `tests/personagem.py` e 25 de formas, buscas, grupos e juntas em `tests/corpos.py`, cada uma em 3D e em 2D.
- Uma foto feita de má-fé é recusada antes de chegar ao Jolt: `src/fisica/memory_reader.cpp` confere corpos, contagens, ordem dos contatos e números. `tests/fuzz/memory_reader.cpp` estraga essa parte e joga a partir dela.
- O resumo final está escrito no teste, e a CI exige o mesmo no Linux e, quando alguém a pede, no Windows.

## Limites

- A espuma e a ondulação ao longe, que são só desenho, não movem quem boia. No mar ele não faz anéis: ali quem marca a água é `wake` e `hull`.
- Cem corpos boiando na onda custam cerca de 3 ms por passo.
- Até 65.536 corpos e 16.384 contatos ao mesmo tempo. Passar disso é erro, não perda silenciosa.
- Até 64 nomes de grupo por partida.
- O personagem sobe o degrau pela curva da sola, sem suavizar a altura. As câmeras prontas amortecem o degrau; uma câmera escrita pelas regras deve fazer o mesmo.
- Um vão só 5 cm mais alto que ele não deixa folga para subir ressaltos lá dentro.
