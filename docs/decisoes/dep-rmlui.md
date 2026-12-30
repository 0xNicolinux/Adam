# RmlUi

- Versão: 6.3
- Licença: MIT
- Motivo: telas e HUD em marcação e estilo parecidos com HTML e CSS, ligados ao estado do jogo.

Só o módulo `interface` o conhece. O desenho é nosso, em `src/render/passes/overlay.cpp`: bordas lisas, recorte arredondado, sombra, borrão e degradês. O nome dos arquivos, os textos e os botões também passam por nós.

Dois remendos, em `cmake/remendo_rmlui.cmake`. O primeiro: clicar em um campo vazio com texto de exemplo (`placeholder`) lia memória além do valor. O sanitizador acusou no inspetor. O segundo: o brilho e a sombra das letras (`font-effect`) eram feitos por um laço que conferia os limites a cada ponto, e um letreiro grande parava o jogo por 90 ms. O novo anda uma linha por vez, dá os mesmos bytes e leva cerca de 11 ms. Ao trocar a versão, a compilação avisa se um dos trechos mudou.

Origem: https://github.com/mikke89/RmlUi
