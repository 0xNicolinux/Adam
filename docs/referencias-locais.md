# Assets e referências de apoio

Material opcional para agentes. A Adam compila e testa sem ele. Os caminhos abaixo são vizinhos do repositório; confira se existem antes de usar.

## Assets

Escolha pelo briefing do jogo, não pelo que já está à mão. Os pacotes Kenney têm um estilo próprio; quando destoar, gere, desenhe ou peça arte ao usuário.

| Onde | Conteúdo | Direitos |
|---|---|---|
| `tools/install_assets.py` | Pacotes Kenney: natureza, cidade, masmorra, carros, espaço, plataforma, UI, sons | CC0 1.0 |
| `BrainAssets/local/` | Cópias de projetos pessoais do autor | Variam. Marcados como `revisar`; não publique sem conferir |

Busque com `python3 tools/asset.py find <termos> --kind modelo|imagem|audio` e importe com `asset.py add`. Os modelos são desenhados em pose estática.

## ../referencias/glsl-studies

Só quando o briefing pedir um efeito desses. Cerca de 450 estudos procedurais em GLSL ES 3.00, MIT, de [gokayfem/glsl-studies](https://github.com/gokayfem/glsl-studies). Veja a imagem em `previews/<coleção>/` antes de abrir o código em `<coleção>/lib/`.

1. Copie o `.glsl` para `shaders/` do jogo. Estudos de tela inteira compilam sem edição: `gfx.shader("nome", s.frame/60)`.
2. Ajuste tempo e parâmetros por uTime e uParams. Muitos estudos têm uniforms próprios que ficam em zero.
3. Os estudos de terreno e volume fazem raymarching caro. Para fundo de jogo, prefira `vfx_*` ou extraia só a técnica, como o mar de Órbita Coral.
4. Registre origem e créditos (`credit.md`, `THIRD_PARTY_NOTICES.md`) no jogo.

## ../referencias/claude-code-game-studios

Framework de jogos de navegador, MIT, de [Donchitos](https://github.com/Donchitos/Claude-Code-Game-Studios). Use como checklist, sem instalar o fluxo dele: `.claude/genres/art-direction.md` e `mashups.md` para direção e ideias; `.claude/agents/` (game-designer, level-designer, sound-designer, qa-tester) para revisar um jogo pronto. O código é voltado ao navegador e não se aplica à Adam.

## Skills

`.agents/skills/` acompanha o repositório. Comece pelo [router](../.agents/skills/router/SKILL.md).
