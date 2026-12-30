# Temporizadores, câmeras e caminhos

O que quase todo jogo refaria nas próprias regras. Tudo aqui fica no estado: a partida continua igual de qualquer foto.

## Temporizadores

```lua
after(1.5, "open", door)       -- chama calls.open(door) daqui a 1,5 s
local tick = every(2, "spawn") -- e esta, de 2 em 2 s
tick:destroy()                 -- cancela

return { calls = { open = function(door) end, spawn = function() end } }
```

A função é dita pelo nome, e não passada direto, porque uma função não cabe na foto. Se o objeto dado sumir, o temporizador some com ele.

## Câmeras

```lua
state.filming = spawn("camera", { cameraStyle = "behind", filmed = hero, filmBack = 7, filmPitch = 0.4, filmSwing = 1.4 })
state.shake = 0.5  -- treme e passa sozinho
```

- **`side`** acompanha de um lado fixo, para 2D e 2.5D. `filmRoom` é quanto o personagem anda sem ela se mexer, e `filmMin` e `filmMax` são as beiras da fase.
- **`behind`** fica atrás de quem anda e chega mais perto quando há uma parede no caminho. Com `filmBack = 0`, vê pelos olhos dele.
- **`still`** não sai do lugar e só vira para olhar.
- Trocar `state.filming` leva a imagem de uma à outra em `filmBlend` segundos. Sem `filming`, as regras escrevem `eye` e `toward`.

Os campos estão em [visual.cpp](../../src/estado/visual.cpp).

## Caminhos

```lua
bug:add("travel")
bug.goAfter, bug.goSpeed, bug.goJump, bug.goDrop = hero, 3, 1.7, 6  -- vai atrás dele, salta e se deixa cair
local way, whole = physics.way(from, to, { radius = 0.3 })          -- só a lista de pontos, e se ela chega lá
```

`travel` anda sozinho: desvia de outros que também andam, olha o caminho de novo três vezes por segundo e escreve `goDone` e `goBlocked`. Com `walker`, ele anda, salta, cai e pega `ferry`. Sem `walker`, voa: em 3D, por cima e em volta das coisas, ou no plano 2D com `flat`.

```lua
spawn("ferry", { kind = "moved", at = a, ferryTo = b, ferryRest = 2, size = v(3, 0.3, 3) })  -- barca ou elevador
```

A engine leva a `ferry` de uma ponta à outra, com quem estiver em cima. Quem tem `travel` e não chega a pé espera na beira, embarca se der tempo e desce do outro lado.

- **Sem Recast, que o plano citava.** Ele prepara a fase antes e não cobre 2D de lado nem saltos. Aqui a cena é cortada em colunas de 20 cm só por onde alguém passa, a partir dos corpos parados. Uma parede que some abre caminho no mesmo passo, e o mesmo código serve a 2D e 3D.
- **Custo medido:** cerca de 0,5 ms por busca em até 60 m e 7 ms em 100 m. Uma busca olha no máximo 16 mil lugares; quem não acha saída vai até onde dá e tenta de novo mais devagar.
- **No ar**, a busca usa cubos do tamanho do corpo e as mesmas colunas de quem anda. Tenta primeiro ir reto. Entre 50 torres, levou 1 ms; para um lugar fechado, 9 ms.
- **Fila:** quando há parede dos dois lados, ninguém tenta passar: cada um segue na velocidade de quem está à frente. Se dois vêm de frente e não cabem, cede quem tem de recuar menos: ele vai para um vão, ou volta até a saída, e quem está atrás recua junto. Em uma ponte sem parede, a beira conta como parede. Quem encosta em outro que já chegou ao mesmo `goTo` também conta como chegado, para um grupo não brigar pelo mesmo ponto.
- **Limites:** só `ferry` entra no plano, não os outros corpos `moved`, e ela precisa ser `box` ou `cylinder`, sem giro. `physics.way` não conta com elas. Quem segue alguém que está em cima de uma só embarca depois que ele desce. Em 2D de lado, dois que se encontram de frente não têm para onde sair: deixe um grupo ignorar o outro com `ignores`.
