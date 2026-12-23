---
name: verify
description: >
  Compila, testa e captura a Adam ou um jogo feito nela. Use depois de mudar src/, templates/,
  tools/ ou um jogo, antes de dizer que a mudança funciona, ou para reproduzir uma falha.
---

# Verificar a Adam

Execute na raiz. Escolha o alvo pela mudança: teste primeiro o que mudou e rode a suíte completa
uma vez, no final. Não repita o que já passou.

## Engine

```sh
ctest --test-dir build/fps --output-on-failure -R '^canvas2d$'   # só o que mudou; -N lista os nomes
bash scripts/check.sh                                            # tudo, uma vez, no final
```

O `ctest` usa o executável que já existe: compile antes com `cmake --build build/fps --parallel`. O
`check.sh` configura, compila em 2D e 3D, testa e confere as skills. Sem OpenGL na máquina, use
`ADAM_3D=OFF bash scripts/check.sh` e diga no relato que o 3D não foi conferido.

Se `games/` existir, a suíte inclui testes dos jogos locais. Ao relatar uma falha, diga se ela é da
engine ou de um deles.

## Jogo

```sh
python3 tools/adam.py check games/nome --shot
```

Joga duas partidas, compara os estados quadro a quadro, confere `expected.json` e salva a captura em
uma pasta nova. Abra a imagem: o código de saída zero não avalia a aparência. No Windows, passe
`--exe build/Release/adam.exe`. Para capturas feitas direto pelo executável no Linux, use
`SDL_VIDEODRIVER=offscreen`.

## Provar que o teste pega o erro

Quando a mudança criar uma regra ou expectativa nova, confirme que ela falha quando deve: copie o jogo
para `build/`, estrague um valor (por exemplo, `"frame": -1` em `expected.json`) e rode `check` na
cópia. O relatório deve apontar esse campo.

## Relatar

Guarde a pasta da primeira falha e use outra na nova tentativa. Informe o comando, o observado, o
esperado e o que só uma pessoa pode avaliar.
