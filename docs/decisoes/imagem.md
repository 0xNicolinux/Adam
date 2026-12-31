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

Um jogo pode escrever os próprios shaders, em Slang:

```c
// lava.slang, usado com spawn("look", { model = "sphere", shader = "lava.slang", dialTint = ... })
void surface(inout Paint paint, Spot spot) {
    const float hot = pow(1 - abs(spot.clouds(spot.local * 4) * 2 - 1), 14);
    paint.glow = spot.dialTint * hot * 4;
}
```

`surface` muda a cor e o acabamento de cada ponto; `bend` leva cada vértice a outro lugar; `screen`, com `state.screenShader`, muda a imagem pronta. Em quem deixa ver através, `spot.eye` e `spot.behind` dizem de onde se olha e a que distância está o sólido atrás: é o que uma nuvem com volume precisa para envolver as coisas sem cortar reto. O que cada uma recebe está em [custom.slang](../../src/render/shaders/custom.slang), e há exemplos em `tests/jogos/sombreados`. O modelo `cloth` é um sprite dividido em 48 por 48, para ter onde dobrar.

Os campos de `look`, `lamp`, `view` e `sky` estão em [visual.cpp](../../src/estado/visual.cpp). `view` e `sky` ficam no objeto `state`.

## Escolhas

- **Sprite é um modelo de dois triângulos.** Passa pelo mesmo shader e pela mesma função de luz que uma malha; não há um caminho 2D separado.
- **A posição saiu do corpo físico.** `at` e `turn` são do componente `place`, que vem junto com `body`, `look` e `lamp`. Assim, um enfeite não precisa de física.
- **As passadas dizem o que leem e onde escrevem.** O grafo calcula as esperas da placa a partir disso, e a validação do Vulkan, com a parte de sincronização ligada, reprova o teste se algo faltar.
- **A janela mostra uma cópia da imagem pronta.** Por isso a captura é igual a ela.
- **Os shaders seguem endereços de memória** e veem todas as texturas em uma lista. Desenhar mais objetos não pede mais ligações.
- **A profundidade é invertida:** 1 perto e 0 no infinito, para sobrar precisão ao longe.
- **O antisserrilhado soma quadros.** Cada um é calculado com um desvio menor que um ponto, e cada ponto da tela sabe quanto andou. A primeira imagem depois de um corte de câmera já nasce somando oito. `state.antialias = false` desliga tudo isso, para pixel art puro.
- **O que volta a aparecer não herda a cor de quem o tapava.** Cada ponto guarda a que distância estava; se o que havia ali estava na frente, o passado é descartado, e a borda é alisada ao longo dela até juntar quadros novos.
- **Na água, segue-se a água e não a malha,** que acompanha a onda. Onde ela é transparente, segue-se o fundo.
- **`--scale 67` calcula a imagem com 67% do lado e a amplia,** para placas mais fracas.
- **Uma imagem depende das anteriores.** Por isso `--shot` desenha também os 16 quadros antes do pedido.
- **A imagem de um `.glb` se repete** quando o desenho passa da borda dela, como manda o glTF. Em sprites e formas prontas ela termina na borda.
- **Cada textura tem versões menores,** feitas ao carregar. A média é da luz, as partes transparentes não escurecem a borda, e folhas finas não somem ao longe. De perto, o pixel art continua nítido.
- **A tela mostra instantes entre dois passos das regras,** com um passo de atraso. O que pula mais de 4 m em um passo não desliza.
- **AgX com contraste 1,25 e saturação 1,3 de partida.** O AgX puro sai lavado. Cada cena ajusta `contrast`, `saturation`, `warmth`, `vignette`, `bloom` e `adaptation` no objeto `state`.
- **`bloom` espalha a luz forte** sem somar luz nova: a imagem não fica mais clara, só vaza em volta do que brilha.
- **`adaptation` imita o olho:** leva cerca de meio segundo para se acostumar. Vem desligada, porque muda a cor que o artista escolheu.
- **O ruído da água e das nuvens lê uma tabela de sorteios,** feita na abertura. Calculado ponto a ponto, ele tomava quase o quadro inteiro em 1440p.
- **A sombra do sol tem quatro alcances.** O primeiro, nítido, vai até um pouco depois do que a câmera olha; o último passa de 200 m. Um se mistura ao seguinte, sem linha entre eles.
- **Só se desenha o que aparece,** na câmera e em cada vista de sombra. Quem está fora da vista mas faz sombra nela continua valendo.
- **A vista é dividida em 3.456 pedaços, e cada um sabe que lâmpadas o alcançam.** Cada ponto só calcula essas.
- **A profundidade é desenhada antes da luz.** A luz é calculada uma vez por ponto da tela, e a oclusão tem de onde ler.
- **A oclusão segue o método GTAO,** escrito a partir do [artigo](https://www.activision.com/cdn/research/Practical_Real_Time_Strategies_for_Accurate_Indirect_Occlusion_NEW%20VERSION_COLOR.pdf). Escurece só a luz do ambiente. `occlusion`, `occlusionReach` e `contactShadow`, no objeto `state`, a ajustam.
- **A luz rebate de uma coisa na outra,** e o céu só ilumina quem o vê. A cena vira cinco cubos de 64 blocos de lado, cada um com o dobro do anterior, em volta da câmera; cada face de bloco recebe sol, lâmpadas e o que rebateu no quadro anterior, e cada ponto da tela segue cones por eles. É o [traçado de cones](https://research.nvidia.com/publication/2011-09_interactive-indirect-illumination-using-voxel-cone-tracing) de Crassin, escolhido por três razões: conta com o que está fora da tela, não pede preparo de quem faz o jogo, e não exige uma placa que siga raios.
- **A cada quadro, só um quarto dos blocos recebe luz de novo,** e cada ponto da tela segue um cone só; os quadros anteriores completam o resto. O pedaço vazio da cena não gasta nada. Em troca, uma luz que muda de repente leva uns quadros a mais para rebater.
- **O que é bem fosco não segue um raio próprio:** usa a luz rebatida que já está pronta. No meio-termo, metade dos pontos segue um raio a cada quadro.
- **`rebound = 0`, no objeto `state`, desliga a luz rebatida:** `skyLight` e `groundLight` voltam a chegar a todo lugar, até dentro de uma caverna. `glow` em `look` ilumina o que está em volta.
- **Uma face de bloco enterrada em outra coisa fica preta.** O chão que passa por baixo da parede receberia o sol de fora e faria um fio claro no rodapé.
- **O que é polido reflete.** `gloss`, em `look`, vai de 0, fosco, a 1, espelho; `metal` faz o objeto só ter reflexo, da cor dele; `finish` é um PNG que diz isso ponto a ponto, como no glTF. Um `.glb` já traz os seus.
- **Um reflexo liso segue um raio pela cena,** com o traçado de raios da placa (`VK_KHR_ray_query`). O ponto achado recebe sol com sombra, lâmpadas e luz rebatida, e pode refletir mais uma vez. Se a câmera também vê esse ponto, vale a cor que já está na tela. O mar e a água parada aparecem no espelho por conta, sem raio. Isso serve a metal, vidro, piso polido, piscina e mar.
- **Em uma placa sem raios, o reflexo procura na tela e, no que ela não mostra, usa os blocos da luz rebatida,** sem contorno nítido, e o mesmo acontece com o que é mais fosco que `gloss = 0.45`. `--no-rays` mostra essa versão. O que é fosco sorteia direções e tira a média dos vizinhos.
- **A cena dos raios só é montada se algo reflete bem.** A forma de cada modelo é montada uma vez; quem segue ossos é posto na pose e montado de novo a cada quadro, do mais perto ao mais longe, até 300 mil triângulos.
- **A neblina tem volume.** `mistSight`, no objeto `state`, diz em quantos metros ela cobre quase dois terços do que está atrás; `mistTop`, `mistColor`, `mistPatches` e `mistWind` dão altura, cor, tufos e vento. O componente `fog` põe um pedaço em um lugar só. O sol, as lâmpadas e a luz rebatida a iluminam, e as coisas fazem sombra nela: por isso há feixes na janela.
- **O ar é dividido em 128 por 72 por 48 caixinhas,** como no [método de Wronski](https://bartwronski.com/wp-content/uploads/2014/08/bwronski_volumetric_fog_siggraph2014.pdf). Cada quadro sorteia um ponto em cada uma, e a soma dos quadros alisa. Depois de 160 m, ela é uma conta sem sombras.
- **Uma marca é uma imagem projetada em uma caixa:** o componente `decal` muda a cor, o relevo e o acabamento do que estiver dentro dela. Serve para sangue, rachadura, poça e pegada. Cada ponto da tela lê só as marcas que alcançam o pedaço dele, como com as lâmpadas. `stains = false`, em `look`, faz um objeto recusar todas; quem segue ossos nunca as recebe, porque elas escorregariam pelo corpo.
- **O que brilha encostado em uma lâmpada não faz sombra dela:** é o vidro da própria lâmpada.
- **Água parada ou de rio é uma caixa cheia:** o componente `pool`. Serve para piscina, lago e rio em 3D, e para tanque visto de lado em 2D; o chão que entra na caixa desenha a margem. `waterRing` abre um anel nela. A placa procura, em cada ponto da tela, onde o raio encontra as ondas, então a água não tem malha nem fica quadriculada de perto. Ela dobra o que está embaixo, perde a cor com a fundura, reflete a tela, os blocos e o céu, brilha com as lâmpadas e desenha linhas de sol no fundo. Com ondas de mais de 8 m, é água aberta: reflete por uma busca curta na tela, que alcança as montanhas, tem um shader sem os raios da placa, porque só de carregá-los ele custa o dobro, e ganha rugas de vento de um desenho pronto (`rippleTable`). O mar que quebra continua sendo outra coisa: [onda.md](onda.md).
- **A água devolve luz:** o sol que ela reflete treme em paredes e tetos perto dela, e o que está no fundo rebate com a cor dela.
- **Água atrás de água:** as que se tapam na tela vêm uma depois da outra, em até quatro camadas, e o que deixa ver através vem antes da água que está na frente dele.
- **Os feixes do sol são exatos.** A sombra dele é lida ao longo da vista de cada ponto, e as caixinhas só dão o resto da luz. Por isso uma fresta fina aparece, e o que passa depressa não deixa rastro no ar.
- **A luz do céu pode vir de uma foto `.hdr`:** `skyAround`. Na carga, ela vira níveis cada vez mais borrados (`src/render/skylight.cpp`): os nítidos servem aos reflexos, e os largos, à luz de quem está na sombra. `skyPhoto` é a imagem que se vê, e as duas passam para a seguinte com `skyPhotoMix`.
- **Atrás de nuvens, o sol não tem disco:** `sunDisc` vai de 0, coberto, a 1. A luz dele não muda.
- **O ar cobre o longe conforme a altura:** `haze` diz em quantos metros, `hazeDrop` o quanto ele rala ao subir e `hazeGlow` o clarão em volta do sol. A cor dele é a do céu naquele rumo.
- **O mundo pode ser redondo só na imagem:** `worldRadius` é o raio do planeta, e tudo baixa com o quadrado da distância até a câmera (`src/render/curve.hpp`). O mar termina em um horizonte curvo, que desce quando a câmera sobe, e a física e as regras continuam planas. A cena dos raios também fica plana: cada raio vira duas cordas da curva, com erro de menos de um metro perto e alguns metros ao longe. Não vale sem perspectiva nem com a onda que quebra. Um chão feito de poucos triângulos enormes não se dobra.
- **A água enxerga as nuvens com volume** pela cobertura delas no rumo do reflexo, sem percorrê-las: elas aparecem no reflexo e tapam o brilho do sol.
- **Nuvens com volume são uma camada que a câmera atravessa:** `cloudThick` e os outros campos `cloud`. São calculadas em um quarto dos pontos e somadas entre os quadros. `cloudShadow` escurece o chão em manchas largas, que não são a sombra exata de cada nuvem.
- **O desfoque de movimento segue a velocidade de cada ponto:** `motionBlur`. Quem a câmera acompanha fica nítido.
- **A água aberta entorta as ondas e ganha ondulações de vento,** para nenhuma crista cruzar a vista em linha reta. O que a distância apaga vira aspereza e alarga o brilho, em vez de cintilar.
- **As partículas fazem sombra e podem bater nas coisas.** A sombra é furada conforme a densidade; o que só soma luz (`additive = 1`) não faz. Com `ricochet`, de 0 a 1, cada uma para ou quica onde bate: `src/jogo/sparks.cpp` traça o voo com raios da física quando ela nasce. É só aparência, e não muda a partida.
- **O desfoque de lente separa a frente do fundo.** Um mapa em blocos de 16 pontos diz até onde chega o disco de quem está antes do foco, e cada leitura vê a média da área dela: sem anéis em volta do que está na frente, e sem pontinhos nas luzes fortes. A fumaça e o vidro têm a própria distância.
- **O céu entra por uma janela pequena.** Além dos cones largos da luz rebatida, raios finos dizem quanto do céu passa quando o cone acha que está quase tudo fechado.
- **O shader do jogo entra dentro dos da engine,** e não no lugar deles. Por isso o que ele muda recebe a mesma luz, neblina e reflexo, a sombra segue a forma nova, e o antisserrilhado sabe quanto cada ponto andou.
- **Ele é compilado na primeira vez em que aparece,** em cerca de meio segundo, e guardado em `.adam/shaders`, na pasta do jogo. Mudar o arquivo com o jogo aberto troca o desenho, e um erro diz o arquivo e a linha. Um jogo empacotado leva o que está guardado e não precisa do compilador.
- **O que deixa ver através é desenhado depois de tudo,** do mais longe ao mais perto, com a mesma luz: `opacity` e `softEdge` em `look`. A sombra dele tem furos que a borda macia mistura.
- **O que é macio pode ser calculado em um quarto dos pontos:** `coarse` em `look`. Uma nuvem percorrida em passos pelo shader do jogo cobre a tela inteira, e é o ponto da tela que custa. A imagem pequena volta à cena só entre pontos à mesma distância, para a nuvem não vazar no contorno do que está na frente dela, e o antisserrilhado soma o resto entre os quadros. Quem tem linhas finas, como chuva e raio, fica de fora.
- **Partículas são contas, não memória.** `emitter` diz quantas nascem e como voam; onde cada uma está sai do número dela e da hora da partida. Uma foto do jogo não as guarda, e o replay as repete. Onde atravessam o chão, somem aos poucos.
- **`pixelRows` liga o pixel art puro:** a cena é calculada com esse número de linhas, a câmera anda de ponto em ponto, e cada ponto vira um quadrado inteiro na tela.
- **`focusBlur` desfoca como uma lente** o que está fora de `focusAt`. Vem desligado. O que está na frente cobre o de trás na medida do disco dele, sem borda dura nem contorno fantasma. Um ponto muito claro e pequeno pode ficar pontilhado.
- **`--times` mostra o tempo de cada passada na placa.** Os números mudam com a placa, por isso nenhum teste depende deles.

## Provado em `tests/imagem.py`, `luz.py`, `reflexos.py`, `neblina.py`, `marcas.py`, `agua.py`, `particulas.py` e `sombreadores.py`

- A imagem lida da janela é idêntica, byte a byte, à da captura.
- Um sprite e a face de uma caixa no mesmo lugar recebem a mesma luz do sol e de uma lâmpada, com diferença de no máximo 1 em 255.
- Sprite faz sombra em malha, malha faz sombra em sprite, e a parte vazada do sprite deixa a luz passar.
- A sombra acompanha objetos e lâmpadas que se movem, no mesmo quadro, e some com eles.
- A borda de uma forma torta tem tons intermediários; com `antialias = false`, só dois.
- Uma caixa que corre 10 pontos por quadro não deixa rastro, nem com a imagem ampliada.
- Um xadrez fino demais para a tela aparece cinza e não muda de um quadro para o outro.
- O brilho cai com a distância, a cena escolhe a cor, e a exposição muda aos poucos.
- A sombra do sol aparece a 0, 7, 16 e 60 m do que a câmera olha.
- Cem lâmpadas iluminam cada uma o seu lugar, com e sem perspectiva.
- O pé de uma caixa escurece, e a cena pode desligar isso.
- Transparentes se misturam na ordem da distância, e o que está atrás de um sólido não aparece.
- Partículas começam e param na hora marcada, e a imagem de um quadro é a mesma sem desenhar os anteriores.
- Em um quarto fechado, o sol e o céu de fora não entram; uma parede que a câmera não vê tinge as outras; o que brilha ilumina em volta; e nada disso treme (`tests/luz.py`).
- Um piso polido mostra a parede, o metal reflete da própria cor, a imagem de acabamento vale ponto a ponto, uma bola de espelho mostra o que está atrás da câmera, com contorno nítido se a placa segue raios, e as lâmpadas brilham no que é polido (`tests/reflexos.py`).
- A fumaça faz sombra e a faísca não, as partículas param ou quicam em uma mesa, e o rastro de quem anda em círculo fica no círculo (`tests/particulas.py`).
- A neblina cobre mais o que está mais longe, uma laje corta o sol nela, a lâmpada acende o ar em volta, e ela respeita a altura e a caixa que a cena dá (`tests/neblina.py`).
- Uma marca pinta só dentro da caixa, de frente e na ordem das camadas, e o relevo dela muda a luz (`tests/marcas.py`).
- A água parada tinge pela fundura, reflete, ondula, faz espuma só no raso, e aparece certa de cima, de lado e por dentro (`tests/agua.py`).
- O shader do jogo muda a cor, fura o objeto e a sombra dele, leva os dois a outro lugar, lê a distância na tela inteira, aponta a linha do erro e funciona sem o compilador (`tests/sombreadores.py`).
- No pixel art puro, cada quadrado da tela tem uma cor só.
- Cada passada parece a sua referência em `tests/imagens/`.

O teste usa a janela sem tela do SDL, que passa pelo mesmo código, mas não pelo compositor do sistema. Em 25/12/2026, uma janela de verdade no Hyprland também deu a mesma imagem, byte a byte.

As três cenas de prova são `tests/jogos/gruta` (2D), `maquete` (2.5D) e `claustro` (3D). A arte foi feita para elas. A sala realista do README fica fora do repositório, com modelos e texturas CC0 da [Poly Haven](https://polyhaven.com/license).

## Limites

- Em movimento, os detalhes finos vistos através da água ficam um pouco mais suaves do que parados.
- A janela é igual à captura, byte a byte, só enquanto a partida tem até 16 quadros. Depois a diferença é o que sobra do passado mais antigo.
- Até 256 lâmpadas à vista. As 42 que mais contam fazem sombra; as outras só iluminam.
- A oclusão só conhece o que está na tela.
- A luz rebatida é larga: o menor bloco tem 12,5 cm, e detalhes menores ficam por conta da oclusão. Uma parede mais fina que um bloco, longe da câmera, pode deixar passar um pouco de luz.
- Um espelho mostra o mar liso, sem a onda que quebra nem a espuma. As partículas e as marcas não aparecem nele, e o mar não reflete o que está dentro dele. O que tem shader do jogo aparece na forma sem `bend` e na cor dos blocos, e um vidro com shader do jogo reflete pelos blocos.
- Sem raios na placa, o que está fora da tela aparece no espelho em blocos de 12,5 cm ou mais.
- Na neblina, os feixes do sol são exatos, mas os das lâmpadas seguem as caixinhas dela: um muito fino some, e quem passa depressa na frente da lâmpada deixa um rastro leve no ar.
- Uma marca fica parada na cena: em algo que anda, é o jogo que a leva junto. Ela não muda a luz rebatida nem pega em transparentes. Cabem 512 à vista.
- Duas águas paradas, uma atrás da outra: a da frente esconde a de trás.
- O que `bend` leva mais longe que metade do tamanho do objeto e meio metro pode sumir na borda da tela, a não ser que o shader diga até onde vai: `static const float bendReach = 3;`, em metros. A física vê o objeto sem o shader do jogo.
- Uma luz que muda de repente rebate por inteiro em um quarto de segundo. Uma lâmpada fora da vista só rebate se couber entre as que fazem sombra.
- Um transparente dentro da água ganha a cor da fundura do que está atrás dele, e não a dele.
- As partículas com `ricochet` traçam o voo inteiro ao nascer, com a cena como está: até três batidas, e sem ver o que se mexer depois. Um emissor desses tem até 4.096 vivas.
- `veer` descreve um círculo. Em uma curva que muda, o rastro mais velho sai um pouco do lugar.
- A água e o céu aberto estão em [onda.md](onda.md).
- No Windows, o GitHub só compila, e só quando alguém pede: lá não há Vulkan para testar.
- No Linux, o GitHub desenha pelo processador (lavapipe). `ADAM_SEM_PLACA=1` dá mais tempo aos testes e uma folga maior às imagens; em uma placa, a exigência não muda.
- Nenhum endereço chega nulo aos shaders. O que a cena não tem aponta para zeros, porque um driver pode ler um endereço mesmo com o ramo desligado, e o lavapipe cai com um nulo.
