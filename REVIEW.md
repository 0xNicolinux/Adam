# Instruções de revisão

Falha grave aqui é quebrar jogos que já existem: replay que diverge, save que não abre, API Lua que muda sem aviso estado que escapa do save, captura sem janela diferente da janela, ou regra de um jogo dentro de `src/`. Isso é sempre importante.

- Uma afirmação sobre comportamento precisa de arquivo e linha como evidência.
- Se o erro faz parte de um padrão, diga, para que todos os casos sejam corrigidos.
- Mudança na API Lua precisa aparecer em `docs/api.md` e ter teste em `tests/`.
- O desenho passa pela GPU na janela e pela CPU na captura: o que só funciona em um dos dois é defeito.
- Arte ou código de terceiros precisa de licença que permita redistribuição, com crédito.
- Pule `src/third_party`, `skills-lock.json` e o que a CI já confere.
- Estilo e nomes são detalhe: relate no máximo cinco.
