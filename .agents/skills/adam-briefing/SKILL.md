---
name: adam-briefing
description: >
  OBRIGATÓRIA antes de criar um jogo novo na Adam. Use quando o usuário pedir um jogo,
  um protótipo, um remake ou "me surpreenda" ("faça um jogo de...", "make me a game",
  "quero um puzzle"). Pergunta estilo visual, direção de arte, inspirações, escopo,
  plataforma/controles e assets existentes, grava brief.json e só então cria o projeto.
  Não usar para corrigir ou ajustar um jogo que já tem brief.json.
---

# Briefing de jogo novo

A Adam não tem estilo da casa. Os modelos, os jogos em `games/` e as capturas do
README são exemplos de mecânica ou obras específicas: **não os use como referência visual**
a menos que o usuário peça. Esta skill vale mais que qualquer orientação genérica de
"escolha uma direção e comece" (router, game-loop, prototype-fast, game-jam).

## Passos

1. **Separe o que já foi dito.** Releia o pedido e anote cada campo respondido. Não pergunte
   de novo. "Um jogo de corrida em aquarela para controle" já responde estilo e controles.
2. **Pergunte o resto, numa só mensagem, e espere.** `python3 tools/brief.py perguntas`
   lista os seis campos e opções. Sempre pergunte o que faltar, mesmo num pedido curto.
   Com seis campos em aberto, agrupe em poucas perguntas numeradas. Se houver ferramenta
   de pergunta com opções, use-a. Enquanto espera, só faça o que independe das respostas
   (ler código, conferir ferramentas). Não crie a pasta do jogo.
3. **Pergunte sem induzir.** Ofereça opções de famílias diferentes, adaptadas ao jogo, sem
   marcar "recomendada" e sem pôr sempre a mesma na frente. Sempre aceite "outro" e "você
   decide". Não sugira tema espacial, neon ou pixel art só porque é fácil de fazer.
4. **Registre.** `python3 tools/brief.py modelo build/briefing.json`, preencha e confira com
   `python3 tools/brief.py conferir build/briefing.json`. Cada campo tem:
   - `"origem": "usuario"`: está no pedido ou foi respondido.
   - `"origem": "delegado"`: o usuário mandou você decidir. Copie a frase dele em `fala` e
     explique a escolha em `justificativa`, ligada ao pedido e não à facilidade técnica.
   Silêncio não é delegação. Nunca invente `fala` nem resposta.
5. **Sem como perguntar** (subagente, execução não interativa): não crie o jogo. Devolva as
   perguntas a quem chamou e informe que o projeto está esperando as respostas.
6. **Referências.** Para telas, HUD e menus, consulte o MCP `opengame-gui` quando disponível:
   `search_screens` pelo estilo ou jogo citado e `get_screen` para olhar a imagem. Registre
   link e crédito no briefing (campo extra `referencias`). Se indisponível, diga isso.
7. **Confirme limites antes de prometer.** Veja "O que a engine não faz" em
   [direção de arte](../../../docs/direcao-de-arte.md). Se o estilo pedido esbarra num
   limite (animação de modelo, shader 2D ou pós-processamento, tela em retrato, SVG),
   avise e ofereça saídas.
8. **Crie.** `python3 tools/adam.py new games/nome [--template X | --dim 3d] --brief build/briefing.json`.
   O briefing vai para `games/nome/brief.json`. `--sem-briefing` é só para testes e CI.
9. **Troque a apresentação.** O modelo entrega mecânica com arte provisória. Reescreva
   `theme` em scene.json e o draw.lua conforme o briefing: formas, silhuetas, composição,
   HUD, telas, textos, nomes, sons. Trocar só as cores não basta. Remova o aviso
   (`theme.placeholder = false`) quando a arte for a definitiva.
10. **Providencie ou peça os assets.** Procure primeiro o que combina com o estilo
    (`tools/asset.py find`), gere o que der, registre licença, e peça ao usuário só o que
    depende dele. Não force um pacote Kenney que destoe do briefing.
11. **Confira contra o briefing.** Olhe capturas de título, jogo e fim lado a lado com as
    respostas e relate o que ficou diferente.

O resto (arquitetura, regras, balanceamento, testes) você decide sozinho. Se o usuário mudar
a direção depois, atualize brief.json.
