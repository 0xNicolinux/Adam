# Adam

Engine C++20 de jogos para agentes: você cria, joga sem janela, confere e entrega evidências a uma pessoa, que avalia o resultado.

- **Jogo novo começa pelo briefing.** Siga a skill [adam-briefing](.agents/skills/adam-briefing/SKILL.md) antes de criar qualquer jogo ou protótipo e espere as respostas, mesmo que outra skill mande escolher a direção sozinha. Sem isso, os jogos saem todos com a mesma cara. Se não houver como perguntar, devolva as perguntas e não crie.
- **Os modelos e jogos locais são referência de mecânica, não de visual**, porque a arte deles é provisória ou de um briefing específico.
- **Para trabalhar em um jogo, abra a skill [router](.agents/skills/router/SKILL.md).** As skills que ela indica não aparecem na lista do Claude Code; abra-as pelo caminho.
- **Telas e HUD:** busque referências no MCP `opengame-gui` e registre link e crédito.
- **Não abra janelas no desktop** sem pedido, porque o usuário está usando a tela. Use `--headless` ou `--agent`.
- **`games/` é local e ignorada pelo Git.** A engine precisa compilar e testar sem ela, e `src/core` não pode conhecer regras de um jogo.
- **O repositório é público.** Ao importar código ou arte, registre origem, versão, licença e atribuição. Antes de propor uma dependência, veja as [escolhas técnicas](docs/stack.md).

Testes: `bash scripts/check.sh` roda tudo, em 2D e 3D. Um build só 2D não compila o código 3D, então não prova nada sobre ele. Para testar uma parte, jogar ou capturar, siga a skill [verify](.agents/skills/verify/SKILL.md).
