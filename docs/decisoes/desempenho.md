# Desempenho

A meta é 1080p a 60 quadros em uma RX 6600, sem o jogo pedir nada. `adam jogo --headless --steps 100 --times` diz quanto cada passada leva.

## Modelos leves de longe

O meshoptimizer faz até cinco versões de cada malha com mais de 200 triângulos, no carregamento (`src/render/levels.cpp`). Todas usam os mesmos vértices, então só a lista de triângulos cresce.

- **A troca não aparece** porque é medida em pontos da tela: cada versão guarda o quanto se afasta da malha inteira, contando também a direção da superfície e a imagem, e só entra quando isso dá menos de 0,6 ponto.
- **As beiradas ficam**, para dois pedaços de terreno vizinhos não abrirem fresta. As emendas da imagem também.
- **A sombra usa a versão que a câmera usa.** Com versões diferentes, a coisa faz sombra em si mesma e fica manchada.
- **Os blocos da luz rebatida usam a malha inteira.** Em blocos grandes, mudar um anel pequeno e aceso muda a cor da sala.
- **Quem tem `bend()` fica com a malha inteira**, porque o shader pode dobrar onde a versão leve não tem vértices. Um shader só com `surface()` não impede as versões leves.
- **Uma faixa estreita de terreno não se divide na largura:** pedaços pequenos demais viram desenhos demais.
- **O arquivo ainda precisa caber na cena.** A versão leve não passa das emendas da imagem, e um modelo gerado com 60 mil triângulos pode parar em 30 mil. Um barracão de 122 mil, dentro de três lâmpadas, custava 9 ms por quadro; com 30 mil, a imagem é a mesma.

## O que não se refaz

- **As sombras largas do sol esperam:** a terceira vista é refeita a cada dois quadros e a quarta, a cada quatro. Acima de 90 quadros por segundo, elas esperam o dobro, que dá o mesmo tempo, e a segunda alterna. O que é menor que um ponto da sombra não é desenhado nela. Cada uma guarda a matriz com que foi desenhada.
- **A sombra de uma lâmpada só é refeita se algo mudar nela** (`src/render/lamp_shadows.cpp`). Cada face guarda um resumo do que foi desenhado. O que balança pelo shader do jogo espera de dois a quatro quadros; personagens e faíscas, nenhum. No planeta redondo a lâmpada baixa junto com o que ilumina enquanto a câmera anda, e a face vale até a inclinação do chão dar meio ponto da sombra.
- **A sombra do que é inteiro usa só os vértices.** Conta como inteiro o que não tem furo na imagem e cujo shader do jogo, pelo texto, não mexe em `cover` nem descarta pontos. Na dúvida, a imagem é lida.
- **O que não precisa de sombra pode dispensá-la** com `shadow = false`: luz, chuva e poeira são desenhadas até nove vezes por quadro à toa.
- **Entre dois passos o estado não é lido de novo.** Uma tela de 180 Hz mostra três quadros por passo, e só o primeiro percorre os objetos, a não ser com o inspetor aberto.
- **O que soma vários quadros faz menos em cada um quando a tela é rápida** (`frame.quick`, acima de 90 por segundo): a neblina refaz metade das fatias e só repete a outra metade, a luz rebatida segue raios em um oitavo da tela em vez de um quarto, e os feixes dão 26 passos em vez de 40. Em um segundo entra a mesma luz ou mais. Em uma floresta com neblina a 180 quadros, a placa foi de 10,2 a 9,0 ms, e a imagem difere em média 0,3 de 255. A 60 quadros nada muda.
- **Os botões são lidos por último** (`Live::run`): primeiro as esperas, a do limite de quadros e a da placa (`Gpu::ready`), e só então a leitura, os passos e o desenho. Antes, o que se apertava esperava junto. Em uma tela de 180 Hz, do botão à imagem foi de 40 para 27 ms.
- **Ninguém espera o quadro chegar à tela** (`VK_KHR_present_wait`): tirava mais 3 ms desse atraso e dobrava o tempo entre os quadros, porque o sistema leva mais de uma volta da tela para mostrar cada um.
- **O que várias passadas leem vai para a placa uma vez por quadro** (`Commands::share`).

## Imagens comprimidas

Uma imagem com mais de 65 mil pontos e mais de 256 cores vira blocos que a placa lê direto: um byte por ponto em vez de quatro, e menos memória lida em cada quadro (`src/render/pack.cpp`).

- **As cores usam BC7**, com erro perto de 50 dB nas imagens da sala realista. **O relevo e o acabamento usam BC5**, porque o BC7 erra demais neles (33 dB em um muro de tijolos). O BC5 guarda dois números: no relevo, o shader calcula o terceiro; no acabamento, o primeiro canal não era usado.
- **O pixel art fica como está**, porque com poucas cores qualquer erro aparece.
- **Comprimir demora e só acontece uma vez.** O resultado fica em `.adam/images/`, com um resumo do arquivo de origem: se ele mudar, é refeito. A pasta pode ser apagada. A sala realista abre em 11 s na primeira vez e em 1,6 s depois; sem comprimir, eram 3,2 s.

## Resolução automática

Na janela, a engine calcula a imagem no maior tamanho em que a placa dá conta de 60 quadros por segundo, de 100% a 50% do lado, e o antisserrilhado a amplia (`src/app/pacer.cpp`). As telas e os textos ficam sempre inteiros.

- **Desce em meio segundo e sobe devagar.** Só sobe quando a conta, no pior caso, diz que o tamanho acima cabe: assim não fica indo e voltando.
- **Só desce se for a placa que segura o jogo.** Com o processador atrasado, uma imagem menor não ajudaria.
- **A troca não aparece.** A soma dos quadros anteriores fica no tamanho da tela, e a da luz rebatida também.
- **Com fita, com `--steps` ou sem janela, a escala é fixa**, para a imagem ser sempre a mesma. `--scale N` fixa a escala na janela, e `--scale auto` liga o ajuste sem janela.
- **Pixel art, com `antialias = false`, não muda de escala.**

## Predefinições gráficas

`state.graphics` vale `auto`, `minimum`, `low`, `medium`, `high` ou `ultra` (`src/render/quality.cpp`). Em `auto`, a janela desce primeiro a resolução e depois a predefinição, e volta quando cabe. Os campos `graphicsScale`, `graphicsShadows`, `graphicsClouds`, `graphicsReflections`, `graphicsLight`, `graphicsMotion`, `graphicsBloom`, `graphicsGrain` e `graphicsShafts` mudam uma parte só; negativo segue a predefinição. `verticalSync`, `frameLimit` e `frameMeter` cuidam da janela. Tudo isso é opção de quem joga e fica guardado.

**Atrás de um menu desfocado, a cena pode parar.** Com `sceneStill`, ela assenta em 40 quadros e fica na última imagem; só as telas são desenhadas, e as regras continuam. Em uma tela de opções de um jogo, a placa foi de 9,6 a 0,2 ms por quadro. Sem isso, com a sincronia ligada, a placa baixava o relógio e a tela caía a 45 quadros por segundo. A cena volta a andar se a janela, a qualidade ou a câmera mudarem.

## Achar um tranco

`--trace arquivo.jsonl` grava uma linha por quadro com quanto levou cada parte no processador e na placa, e o que carregou tarde. A média de `--times` esconde um quadro ruim; aqui ele aparece com o culpado ao lado. Com `--rate 180`, ele desenha três quadros por passo, como em uma tela de 180 Hz: a 60 Hz, a placa baixa o relógio e o processador lê o mundo a cada quadro, e as contas saem outras. Se `ms` passa muito da soma das partes, falta cronômetro em alguma: foi assim que se achou o desenho das telas.

- **Um corte de câmera soma duas imagens, e não oito.** Oito de uma vez eram um tranco de mais de 100 ms. Uma captura continua com as oito.

## Quanto custa cada coisa

Medido em 1280x720 em uma RX 9060 XT, em 26/12/2026. Serve para comparar uma coisa com a outra, não como meta.

| O quê | Custo |
| --- | --- |
| Raios nos reflexos | montar a cena: 0,03 a 0,3 ms; um espelho em meia tela: até 3 ms; bolas e pisos polidos: 0,5 ms. Pelos blocos, os mesmos pisos levam o dobro |
| Reflexo no mar | com raios, 2 ms; pelos blocos, 8 a 13 ms |
| Luz rebatida | 6 ms em 1080p em um pátio fechado (iluminar os blocos: 2,2; juntar em cada ponto: 4) |
| Feixes nítidos na neblina | 0,3 ms |
| Desfoque da lente | 0,2 ms |
| 200 bonecos andando, vistos de cima | 14 ms na placa; no processador, 5,5 ms de caminhos e 0,5 ms de física |
| 200 bonecos vistos do chão, com piso polido | até 31 ms na placa, 11 deles em reflexos: passa dos 60 quadros, e a resolução automática cai |

Só os 25 bonecos mais próximos entram na cena dos raios; os outros aparecem no reflexo pela tela e pelos blocos.

## Primeira abertura

Na primeira vez a placa precisa preparar os shaders, e a Adam os prepara todos em paralelo, dos maiores aos menores: uns 0,8 s em um jogo simples e 1,9 s no maior que testamos. Depois eles ficam guardados.

## Núcleos

A física usa metade dos núcleos, até 8, e o resultado é o mesmo com qualquer número. Outras threads, até 4, adiantam o que as cenas por perto vão pedir.

## Memória da placa

Um modelo ou imagem que já foi para a placa fica lá, mesmo com a cena fechada, até o conjunto passar de 60% da memória dela. Aí sai o que ninguém usa há mais tempo, desde que não tenha aparecido nos últimos dois segundos (`src/render/assets.cpp`). Quando a cena volta a ficar por perto, as outras threads preparam tudo de novo antes de ela abrir. `--memory MB` muda o limite, para simular uma placa menor, e `--times` diz quanto está em uso.
