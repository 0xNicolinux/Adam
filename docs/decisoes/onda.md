# Onda

Uma onda que quebra é um corte 2D animado, varrido ao longo da crista. Não há simulação de fluido: quem desenha a forma é o jogo, ponto por ponto, em `wave.luau`.

## Como se usa

```lua
state.wave = spawn("wave", { waveAge = 3, peel = 0.16, travel = 7, aging = 1.1 })
-- A cada passo, as regras a fazem andar e envelhecer:
state.wave.at += vector.create(0, 0, 7 / 60)
state.wave.waveAge += 1.1 / 60

local at, normal, foam, skin = waves.at(state.wave, u, x)  -- um ponto da água
local u = waves.near(state.wave, point, hint)            -- o ponto da água mais perto
local room = waves.over(state.wave, point)               -- metros até o teto, ou nil a céu aberto
```

- `wave.luau` devolve uma lista de idades, da ondulação à espuma. Cada idade é uma fileira de `vector.create(distância, altura, espuma)`, do mar aberto até a praia. O exemplo é o de [tests/jogos/mar](../../tests/jogos/mar/wave.luau).
- A crista corre no eixo x, e a onda anda para +z. A idade cai `peel` por metro em +x; por isso a quebra corre para lá, a `aging / peel` metros por segundo.
- Os campos estão em [visual.cpp](../../src/estado/visual.cpp). `sky` ganhou `dome`, `zenith` e `clouds`, o céu aberto.
- O rastro na água é uma fila de objetos com `wake`. Cada um guarda em `mark` o `x` e o `skin` de onde passou, e as regras contam `wakeTime`, os movem e os apagam. O `skin` de um ponto parado no mundo não muda enquanto a onda passa. Na parede a água também é levada para a frente, então quem quiser um rastro convincente recalcula o `mark` com uma subida mais lenta que `travel`.
- `controls.luau`, também opcional, liga ações a teclas: `return { left = { "Left", "A" } }`. Com `--tape`, o teclado não interfere.
- `--show shapes` mostra tudo em cinza, para julgar forma e câmera sem a cor.

## Escolhas

- **Uma tabela só.** As regras e a placa leem os mesmos pontos, com as mesmas contas (B-spline cúbica nos dois sentidos). "Está no tubo" é a água que se vê acima da cabeça, não uma caixa aproximada.
- **B-spline, e não uma curva que passe pelos pontos:** a superfície sai lisa, sem ondular entre eles. O preço é que a crista fica um pouco abaixo do ponto mais alto.
- **O mar inteiro é a mesma malha.** Fora do corte ela segue plana até o horizonte, sem emenda.
- **O que é só aparência** não volta às regras: volume da espuma, ondinhas, borrifo e as ondulações ao longe. O borrifo é calculado a partir do número da gota e do tempo, sem memória.
- **A espuma fica presa à água, não à onda.** Quando a onda passa, os fios sobem pela parede.
- **O sombreador da água é da engine**, com cores e transparência escolhidas pelo jogo. Sombreadores do próprio jogo ainda não existem.

## Provado

- Em `tests/onda.py`, uma prancha entra no tubo e sai dele. Uma foto de cada um dos 401 quadros, aberta em outro processo, continua idêntica.
- Em `tests/imagem.py`, bolinhas postas pelas regras a 5 cm da superfície aparecem do lado de fora e somem do lado de dentro, e um rastro aparece exatamente onde foi deixado.

## Limites

- Uma onda por vez, sempre no mesmo sentido, sem girar.
- A quebra é regular: não há trechos que fecham de repente, a menos que o jogo mude `waveAge` ou `peel`.
- As lâmpadas não iluminam a água.
- A água só mostra o que está atrás dela na tela: não reflete objetos.
- As regras veem a água lisa. A espuma desenhada fica até uns 40 cm acima dela.
- O fundo tem uma profundidade só. A praia, com areia molhada e linha d'água, é da etapa 8.
