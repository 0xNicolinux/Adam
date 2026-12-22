# Adam para agentes · plano de evolução

O marco é criar um jogo pequeno de cada dimensão em uma cópia limpa, executar uma partida sem janela e reproduzir uma falha pelo quadro. O revisor deve conseguir repetir a partida sem a biblioteca pessoal de assets.

## Como trabalhar hoje

Compile pela [raiz](../README.md#compilar) e siga o [guia prático](agentes.md). Projetos descartáveis podem ficar em build/; `--sem-briefing` é só para teste da própria engine.

```sh
python3 tools/adam.py new build/primeiro --sem-briefing
python3 tools/adam.py check build/primeiro --shot
python3 tools/adam.py new build/cena --dim 3d --sem-briefing
python3 tools/adam.py check build/cena --shot
```

Uma aprovação automática ainda exige avaliação humana da jogabilidade e do visual.

## Estado

O antigo protótipo modular (engine/, CMake separado com memória, jobs e passo fixo) não executava jogos e saiu do repositório. A modularização passou a acontecer em [src/](arquitetura.md), com cada módulo ligado a um teste.

## Ordem proposta

| Etapa | Trabalho | Critério para avançar |
|---|---|---|
| 1 · Publicação | Revisar arquivos, licença, créditos e dependências. CI Linux para 2D e 3D. | Uma cópia limpa passa no CTest sem referências locais. Registrar Windows separadamente. |
| 2 · Ferramentas dos agentes | [Gerador, briefing, diagnóstico e verificação](agentes.md). Versionar o formato JSONL. | Criar dois projetos, provocar uma falha em cada um e localizar o primeiro quadro divergente com entrada, estado e captura. |
| 3 · 2D | Mapas, colisão e câmera sobre os modelos; ampliar o adaptador Box2D. | Validar pouso, salto e colisão lateral por replay. |
| 4 · 3D | Experimentar Recast/Detour para navegação e ozz-animation para animação esquelética, um recurso por vez. | Um personagem contorna um obstáculo e troca de animação, verificado por estado e captura. |
| 5 · Desempenho | Medir tempo por quadro, memória e compilação antes de ECS, jobs ou alocadores próprios. | Migrar apenas com benefício medido e testes de compatibilidade. |

Para cada biblioteca, registrar versão, origem, integridade, licença, avisos redistribuíveis e plataformas. Manter tipos externos atrás de uma API pequena e demonstrá-la num teste.

## Antes de publicar

- Conferir `git status --short --untracked-files=all` e `git diff --cached --check`.
- Manter jogos, builds, caches, credenciais, capturas temporárias e acervo pessoal fora do Git.
- Confirmar que a engine compila e testa só com arquivos versionados.
