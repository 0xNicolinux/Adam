# Onda

Cada onda que quebra é um corte 2D animado, varrido ao longo da crista. Não há simulação de fluido: quem desenha a forma é o jogo, ponto por ponto, em `wave.luau`.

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
- **Várias ondas:** até oito objetos com `wave`, um atrás do outro. Cada uma tem idade, tamanho e velocidade próprios, e o mar se divide no meio do trecho plano entre elas. Deixe entre duas pelo menos o comprimento do corte: mais perto, uma delas é cortada.
- **Qualquer direção:** `turn = v(0, giro, 0)` gira o mar inteiro em volta da origem da cena. O `x` de `waves.at` e o de `mark` passam a ser o lugar ao longo da crista, que `waves.near` também devolve.
- **O que boia** sobe e desce a onda com [`buoy`](fisica.md#o-que-boia). Escreva em `travel` e `aging` o que as regras fazem com ela: é daí que sai o empurrão da água.
- Sem giro, a crista corre no eixo x, e a onda anda para +z. A idade cai `peel` por metro em +x; por isso a quebra corre para lá, a `aging / peel` metros por segundo.
- Os campos estão em [visual.cpp](../../src/estado/visual.cpp). `sky` ganhou `dome`, `zenith` e `clouds`, o céu aberto.
- O rastro na água é uma fila de objetos com `wake`. Cada um guarda em `mark` o `x` e o `skin` de onde passou, e as regras contam `wakeTime`, os movem e os apagam. O `skin` de um ponto parado no mundo não muda enquanto a onda passa. Na parede a água também é levada para a frente, então quem quiser um rastro convincente recalcula o `mark` com uma subida mais lenta que `travel`.
- `controls.luau`, também opcional, liga ações a teclas: `return { left = { "Left", "A" } }`. Com `--tape`, o teclado não interfere.
- `--show shapes` mostra tudo em cinza, para julgar forma e câmera sem a cor.

## Escolhas

- **Uma tabela só.** As regras e a placa leem os mesmos pontos, com as mesmas contas (B-spline cúbica nos dois sentidos). "Está no tubo" é a água que se vê acima da cabeça, não uma caixa aproximada.
- **B-spline, e não uma curva que passe pelos pontos:** a superfície sai lisa, sem ondular entre eles. O preço é que a crista fica um pouco abaixo do ponto mais alto.
- **O mar inteiro é a mesma malha.** Fora do corte ela segue plana até o horizonte, sem emenda.
- **O que é só aparência** não volta às regras: volume da espuma, dedos da borda do lábio, ondinhas, borrifo e as ondulações ao longe. O borrifo é calculado a partir do número da gota e do tempo, sem memória.
- **A espuma fica presa à água, não à onda.** Quando a onda passa, os fios sobem pela parede.
- **O sombreador da água é da engine**, com cores e transparência escolhidas pelo jogo. Os shaders do próprio jogo valem para objetos e para a tela, não para a água.

## Provado

- Em `tests/onda.py`, uma prancha entra no tubo e sai dele. Uma foto de cada um dos 401 quadros, aberta em outro processo, continua idêntica.
- Três ondas em um mar girado, com caixas e bolas boiando, continuam idênticas a partir de fotos, e a água não tem emenda de uma onda para a outra.
- Em `tests/imagem.py`, bolinhas postas pelas regras a 5 cm da superfície aparecem do lado de fora e somem do lado de dentro, e um rastro aparece exatamente onde foi deixado.

## Limites

- **O lábio que passa entre a câmera e o que ela olha se desfaz**, para não tomar a tela. É só no desenho e só enquanto cruza essa linha: dentro do tubo, o teto continua inteiro. O borrifo que passa por essa linha também rareia.
- **O borrifo é do ar ou da água conforme onde nasceu.** Solto na superfície, ele continua por cima mesmo depois que a onda passa por aquele lugar; solto a mais de 15 cm de fundura, é visto através da água.
- As ondas que quebram em um mar vão todas para o mesmo lado. O que cruza é a ondulação (`swell`), que ergue e baixa tudo por igual e não quebra; ao longe ela some, porque a malha ali é mais larga que ela.
- `peelRagged` faz a quebra andar aos trechos, sempre nos mesmos lugares do mar.
- Cada onda a mais desenha a malha do mar e o borrifo outra vez.
- Sem raios na placa, o que está fora da tela aparece no reflexo em blocos, e não nítido.
- As regras veem a água lisa. A espuma desenhada fica até uns 40 cm acima dela, e onde há espuma a ponta do lábio desce até cerca de 1 m.
- O fundo tem uma profundidade só.
