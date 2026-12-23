---
name: input-systems
description: >
  Entrada na Adam: teclado, mouse, controle, troca de botões e ícones. Use para suporte a controle,
  menu de controles, toque perdido, analógico ou ícone do botão errado na tela.
---

# Entrada

O jogo lê ações (`input.action`, `tap.boost`), nunca teclas. A tabela está em [Entradas](../../../docs/api.md#entradas).

- `local tap = adam.edges(s, input)` uma vez por passo, no começo de `step`, antes de qualquer `return`.
- Tecla própria: `bindings` em scene.json. Esc como pausa: `"escape":"pause"`, e feche com `s.quit = true`.
- Troca de botões e o resto das opções: `adam.options`. Já resolve conflito trocando as duas ações.
- Mostre botões com `adam.icon(s, "action", x, y)`, nunca com texto fixo "aperte Espaço". Ele muda com o aparelho.
- Analógico: `axisX` tem zona morta. Para menu use `tap.left`, que já vem do analógico.
- Mirar: `aimX`, `aimY` no controle, `pointerX`, `pointerY` no mouse. Use o que `input.device` indicar.

## Acessibilidade

Toda ação que se segura precisa de uma alternativa por toque. Nada exige dois botões distantes ao mesmo tempo. Tudo no menu funciona só com direcional e um botão.

## Conferir

Fitas usam os mesmos nomes: `{"steps":1,"input":{"action":true,"device":"xbox"}}`. Vibração, ícone de um controle específico e sensação do analógico só uma pessoa confere.
