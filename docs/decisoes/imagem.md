# Imagem

O módulo `gpu` é o único que conhece o Vulkan. O `render` lê o estado da partida e monta o plano de cada quadro. A partida é a mesma com ou sem desenho.

## Como se usa

```lua
spawn("look", { image = "robo.png", relief = "robo_relevo.png", at = vector.create(0, 1, 0) })
spawn("look", { model = "sphere", tint = vector.create(0.8, 0.5, 0.2) })
spawn("lamp", { at = vector.create(0, 2, 1), light = vector.create(1, 0.7, 0.4), power = 6 })
state.lens = 0  -- câmera sem perspectiva, para 2D e 2.5D
```

```sh
build/dev/adam PASTA                                     # janela
build/dev/adam PASTA --headless --steps 60 --shot a.png  # captura
build/dev/adam PASTA --headless --steps 360 --shots build/v  # um PNG por quadro, para vídeo
build/dev/adam PASTA --headless --shot a.png --show shadows --validate
```

Os campos de `look`, `lamp`, `view` e `sky` estão em [visual.cpp](../../src/estado/visual.cpp). `view` e `sky` ficam no objeto `state`.

## Escolhas

- **Sprite é um modelo de dois triângulos.** Passa pelo mesmo shader e pela mesma função de luz que uma malha; não há um caminho 2D separado.
- **A posição saiu do corpo físico.** `at` e `turn` são do componente `place`, que vem junto com `body`, `look` e `lamp`. Assim, um enfeite não precisa de física.
- **As passadas dizem o que leem e onde escrevem.** O grafo calcula as esperas da placa a partir disso, e a validação do Vulkan, com a parte de sincronização ligada, reprova o teste se algo faltar.
- **A janela mostra uma cópia da imagem pronta.** Por isso a captura é igual a ela.
- **Os shaders seguem endereços de memória** e veem todas as texturas em uma lista. Desenhar mais objetos não pede mais ligações.
- **A profundidade é invertida:** 1 perto e 0 no infinito, para sobrar precisão ao longe.
- **O antisserrilhado soma quadros.** Cada um é calculado com um desvio menor que um ponto, e cada ponto da tela sabe quanto andou. A primeira imagem depois de um corte de câmera já nasce somando oito. `state.antialias = false` desliga tudo isso, para pixel art puro.
- **Na água, segue-se a água e não a malha,** que acompanha a onda. Onde ela é transparente, segue-se o fundo.
- **`--scale 67` calcula a imagem com 67% do lado e a amplia,** para placas mais fracas.
- **Uma imagem depende das anteriores.** Por isso `--shot` desenha também os 16 quadros antes do pedido.
- **Cada textura tem versões menores,** feitas ao carregar. A média é da luz, as partes transparentes não escurecem a borda, e folhas finas não somem ao longe. De perto, o pixel art continua nítido.
- **A tela mostra instantes entre dois passos das regras,** com um passo de atraso. O que pula mais de 4 m em um passo não desliza.
- **AgX com contraste 1,25 e saturação 1,3.** O AgX puro sai lavado. Cada cena terá o próprio ajuste na etapa 5.

## Provado em `tests/imagem.py`

- A imagem lida da janela é idêntica, byte a byte, à da captura.
- Um sprite e a face de uma caixa no mesmo lugar recebem a mesma luz do sol e de uma lâmpada, com diferença de no máximo 1 em 255.
- Sprite faz sombra em malha, malha faz sombra em sprite, e a parte vazada do sprite deixa a luz passar.
- A sombra acompanha objetos e lâmpadas que se movem, no mesmo quadro, e some com eles.
- A borda de uma forma torta tem tons intermediários; com `antialias = false`, só dois.
- Uma caixa que corre 10 pontos por quadro não deixa rastro, nem com a imagem ampliada.
- Um xadrez fino demais para a tela aparece cinza e não muda de um quadro para o outro.
- Cada passada parece a sua referência em `tests/imagens/`.

O teste usa a janela sem tela do SDL, que passa pelo mesmo código, mas não pelo compositor do sistema. Em 25/12/2026, uma janela de verdade no Hyprland também deu a mesma imagem, byte a byte.

Para ver sombras em movimento, com física: `build/dev/adam tests/jogos/vultos`.

## Limites

- Em movimento, os detalhes finos vistos através da água ficam um pouco mais suaves do que parados.
- A janela é igual à captura, byte a byte, só enquanto a partida tem até 16 quadros. Depois a diferença é o que sobra do passado mais antigo.
- Até 8 lâmpadas, todas com sombra. A do sol cobre 30 m em volta do ponto que a câmera olha.
- Sem transparência parcial: cada ponto aparece inteiro ou some.
- Só quatro formas prontas; malhas de arquivo chegam nas etapas 6 e 7.
- A água e o céu aberto estão em [onda.md](onda.md).
- No Windows, o GitHub só compila: lá não há Vulkan para testar.
