---
name: save-systems
description: >
  Saves e progresso na Adam: o que guardar, vagas, retorno, recordes e versões antigas. Use para
  continuar partida, várias vagas, save que quebra depois de uma atualização.
---

# Saves

O estado inteiro já é o save: se o jogo passa no `check`, ele salva e volta igual em qualquer quadro.

| Guardar | Onde |
|---|---|
| recordes, desbloqueios, preferências | `s.persist`, gravado sozinho |
| partida | `adam.save(s, 1, {lugar="Ponte", tempo=s.t})` e `adam.load(s, 1)` |
| salvar sozinho | `adam.save(s, "auto", ...)` ao trocar de sala, nunca no meio de uma luta |

- Mostre as vagas por `s.persist.slots`, com o que ajude a reconhecer: lugar, tempo, progresso.
- Peça confirmação antes de sobrescrever.
- O que não muda (mapas, textos, preços) fica em Lua ou em `adam.data`, fora de `s`.
- Cada gravação mantém a anterior em `.bak` e volta para ela se o arquivo estragar.

## Quando o jogo muda

Ponha `versao` no estado e, no começo de `step`, atualize saves antigos em degraus: `if s.versao < 2 then ... s.versao = 2 end`. Guarde um save de cada versão publicada em `fitas/` e carregue-o com `--load` antes de publicar.
