---
name: adam-briefing
description: >
  Use antes de criar um jogo novo na Adam: quando o usuário pedir um jogo, um protótipo, um
  remake ou "me surpreenda" ("faça um jogo de...", "make me a game", "quero um puzzle").
  Pergunta estilo visual, direção de arte, inspirações, escopo, plataforma/controles e assets
  existentes, grava brief.json e só então cria o projeto. Não use para corrigir ou ajustar um
  jogo que já tem brief.json.
---

# Briefing de jogo novo

O briefing existe porque jogos feitos sem direção saem iguais: fundo escuro, neon, tema espacial.
Os modelos, os jogos em `games/` e as capturas do README mostram mecânica; só os use como
referência visual se o usuário pedir.

## Perguntar

1. Anote o que o pedido já responde. "Um jogo de corrida em aquarela para controle" já traz
   estilo e controles, então não pergunte isso de novo.
2. Pergunte o que falta, numa só mensagem, e espere. `python3 tools/brief.py perguntas` lista os
   seis campos e as opções. Agrupe-os em até 3 perguntas, com a ferramenta de perguntas se houver.
   Enquanto espera, leia código e confira ferramentas, mas não crie a pasta do jogo.
3. Não induza a resposta. Ofereça famílias de estilo diferentes, adaptadas ao jogo, sem marcar uma
   como recomendada, e aceite "outro" e "você decide".

Sem como perguntar (subagente, execução não interativa), devolva as perguntas a quem chamou, diga
que o projeto está esperando e não crie o jogo.

## Registrar

`python3 tools/brief.py modelo build/briefing.json` cria o esqueleto e
`python3 tools/brief.py conferir build/briefing.json` valida. A `origem` de cada campo é:

- `usuario`: está no pedido ou foi respondido.
- `delegado`: o usuário mandou você decidir. Copie a frase dele em `fala` e, em `justificativa`,
  ligue a escolha ao pedido, não à facilidade técnica.

Silêncio não é delegação. Não invente resposta nem `fala`: o revisor usa esse registro para saber
o que o usuário de fato escolheu.

Para telas, HUD e menus, busque referências no MCP `opengame-gui` pelo estilo ou jogo citado, veja
a imagem e guarde link e crédito no campo extra `referencias`. Se ele não estiver disponível, avise.

Se o estilo esbarrar em um limite da engine (animação de modelo, shader 2D, pós-processamento, tela
em retrato, SVG), avise e ofereça saídas antes de criar. A lista está em
[direção de arte](../../../docs/direcao-de-arte.md).

## Criar

`python3 tools/adam.py new games/nome [--template X | --dim 3d] --brief build/briefing.json`
copia o briefing para `games/nome/brief.json`.

O modelo entrega a mecânica com arte provisória. Refaça a apresentação conforme o briefing: `theme`
em scene.json e, em draw.lua, formas, silhuetas, composição, HUD, telas, textos, nomes e sons.
Trocar só as cores não basta. Quando a arte for a definitiva, ponha `theme.placeholder = false`.

Procure primeiro assets que combinem com o estilo (`tools/asset.py find`), gere o que der, registre
a licença e peça ao usuário só o que depende dele. Um pacote Kenney que destoa do briefing não serve.

O jogo está pronto para revisão quando as capturas de título, partida e fim correspondem às
respostas. Relate o que ficou diferente. Se o usuário mudar a direção depois, atualize brief.json.
