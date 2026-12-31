# A abertura

Todo jogo aberto em uma janela começa com a abertura da Adam, por 7 segundos. Um pó de letras flutua no escuro, se junta e forma a maçã. Um sopro a acende, a mordida abre uma luz, vem o nome, e a câmera entra pela mordida até o jogo. Adam é Adão, e a maçã é a primeira criação.

- **É obrigatória e nenhum botão a pula.** Fechar a janela continua valendo. O jogo não tem como desligá-la.
- **A partida não sabe dela.** O mundo fica no quadro 0 e só anda, sem nenhum comando, no último segundo, quando já aparece pela mordida. Com fita, com `--steps`, sem janela e na janela sem tela dos testes, ela não toca: um replay continua idêntico.
- **Segue o relógio, e não os quadros,** para não se afastar do som em um computador lento.
- **É desenhada pela interface.** São as mesmas ordens de [overlay.hpp](../../src/render/overlay.hpp) que uma tela usa, com um recorte por onde o jogo aparece. Não há passada nem shader só dela.
- **A maçã é texto,** em [opening_art.hpp](../../src/app/opening_art.hpp), e não uma imagem.
- **Não mostra créditos.** Só a maçã e o nome. As licenças das bibliotecas vão em `licencas.txt`, dentro do executável.
- **O volume é o que quem joga escolheu,** no canal da música.

`python3 tools/abertura.py` refaz as letras (`letras FONTE`) e o som (`som`). As letras são da JetBrains Mono Bold, licença OFL 1.1, em uma imagem. O som é todo feito por conta, sem nenhuma gravação: um piano de feltro ouvido de perto, como numa fita velha, um sopro e a mordida. São poucas notas de propósito: Lá Ré Lá Mi, o motivo de A-D-A-M, e silêncio em volta.

Para ver sem janela: `adam PASTA --headless --opening 224 --shot a.png`, ou `--opening 500 --shots pasta --sound a.wav` para filmar.
