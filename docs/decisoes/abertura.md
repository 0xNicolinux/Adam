# A abertura

Todo jogo aberto em uma janela começa com a abertura da Adam, por cerca de 10 segundos. Os créditos das bibliotecas aparecem primeiro e são o pó: as letras deles voam e formam a maçã. Um sopro a acende, a mordida abre uma luz, vem o nome, e a câmera entra pela mordida até o jogo. Adam é Adão, e a maçã é a primeira criação.

- **É obrigatória e nenhum botão a pula.** Fechar a janela continua valendo. O jogo não tem como desligá-la.
- **A partida não sabe dela.** O mundo fica no quadro 0 e só anda, sem nenhum comando, no último segundo, quando já aparece pela mordida. Com fita, com `--steps`, sem janela e na janela sem tela dos testes, ela não toca: um replay continua idêntico.
- **Segue o relógio, e não os quadros,** para não se afastar do som em um computador lento.
- **É desenhada pela interface.** São as mesmas ordens de [overlay.hpp](../../src/render/overlay.hpp) que uma tela usa, com um recorte por onde o jogo aparece. Não há passada nem shader só dela.
- **A maçã é texto,** em [opening_art.hpp](../../src/app/opening_art.hpp), e não uma imagem. Ali também estão os créditos: uma dependência nova pede uma linha, e `tests/abertura.py` reprova se ela faltar.
- **Fala português ou inglês,** conforme a língua do jogo; sem textos no jogo, conforme a do sistema.
- **O volume é o que quem joga escolheu,** no canal da música.

`python3 tools/abertura.py` refaz as letras (`letras FONTE`) e o som (`som PASTA`). As letras são da JetBrains Mono Bold, licença OFL 1.1, em uma imagem. O som é montado pelo script só com gravações reais, todas CC0 1.0: piano Steinway B, harpa de concerto, taças, prato e bumbo da [VCSL](https://github.com/sgossner/VCSL), Versilian Community Sample Library; e, na mordida, três gravações de um picles sendo mordido (`eating_a_pickle` 12, 13 e 14), de [strangehorizon](https://archive.org/details/710593-strangehorizon-giltbronze-rain-2-13nov-2023). As gravações não entram no repositório: o script baixa as que faltarem na pasta.

Para ver sem janela: `adam PASTA --headless --opening 400 --shot a.png`, ou `--opening 680 --shots pasta --sound a.wav` para filmar.
