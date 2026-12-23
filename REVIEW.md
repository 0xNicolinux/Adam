# Instruções de revisão

Falha grave aqui é quebrar jogos que já existem: replay que diverge, save que não abre, API Lua que muda sem aviso ou regra de um jogo dentro de `src/core`. Isso é sempre importante.

- Uma afirmação sobre comportamento precisa de arquivo e linha como evidência.
- Se o erro faz parte de um padrão, diga, para que todos os casos sejam corrigidos.
- Mudança na API Lua precisa aparecer em `docs/api.md` e ter teste em `tests/`.
- Código usado pelo 2D e pelo 3D (`text`, `input`, `runtime`, `render2d/toolkit`) precisa funcionar nos dois.
- Arte ou código de terceiros precisa de licença que permita redistribuição, com crédito.
- Pule `src/third_party`, `skills-lock.json` e o que a CI já confere.
- Estilo e nomes são detalhe: relate no máximo cinco.
