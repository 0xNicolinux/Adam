# Adam

Engine de jogos 2D, 2.5D e 3D para agentes: você cria, joga sem janela, confere e entrega evidências a uma pessoa, que avalia o resultado.

- **Jogo novo começa pelo briefing.** Siga a skill [adam-briefing](.agents/skills/adam-briefing/SKILL.md) antes de criar qualquer jogo ou protótipo e espere as respostas, mesmo que outra skill mande escolher a direção sozinha. Sem isso, os jogos saem todos com a mesma cara. Se não houver como perguntar, devolva as perguntas e não crie.
- **Os modelos e jogos locais são referência de mecânica, não de visual**, porque a arte deles é provisória ou de um briefing específico.
- **Para trabalhar em um jogo, abra a skill [router](.agents/skills/router/SKILL.md).** As skills que ela indica não aparecem na lista do Claude Code; abra-as pelo caminho.
- **Telas e HUD:** busque referências com `python3 tools/telas.py` e registre link e crédito.
- **Não abra janelas no desktop** sem pedido, porque o usuário está usando a tela. Use `--headless` ou `--agent`; `build/adam <pasta>` sozinho abre uma.
- **Jogos não entram neste repositório.** Crie cada um em outra pasta, por exemplo `../adam-jogos/nome`; aqui ficam só a engine, os modelos e as imagens do README. Não publique jogo em Releases sem pedido: eles podem ser vendidos. Regra de um jogo não entra em `src/`.
- **O repositório é público.** Ao importar código ou arte, registre origem, versão, licença e atribuição. Antes de propor uma dependência, veja as [escolhas técnicas](docs/stack.md).

## Branch da 3.0

A engine está sendo reescrita do zero nesta branch, conforme o [plano](docs/plano-3.0.md). A 2.0 fica na `main`; `templates/`, `tools/` e os outros documentos ainda são dela, até a etapa que os porta.

- **Não traga código da 2.0 em bloco.** O que valer a pena volta arquivo por arquivo, revisado.
- **Módulos:** [camadas.toml](camadas.toml) diz quem enxerga quem. `scripts/regras.py` reprova o resto.
- **Mudar camadas, limites, regras ou imagem de referência** pede a aprovação do Nícolas e um commit só disso, sem `src/`.
- **Dependência nova** pede uma ficha em [docs/decisoes](docs/decisoes/README.md).

Testes: `bash scripts/check.sh` compila e roda tudo. Para testar uma parte, siga a skill [verify](.agents/skills/verify/SKILL.md).
