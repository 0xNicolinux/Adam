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
cmake --build build/dev && ctest --test-dir build/dev --output-on-failure -R '^unidade$'
bash scripts/check.sh     # tudo, uma vez, no final
```

`ctest --test-dir build/dev -N` lista os nomes. O `ctest` usa o executável que já existe, então compile
antes. O `check.sh` confere regras e formato, compila e testa os presets `dev` e `memoria` e roda o
clang-tidy. Os testes `plantado_*` contêm erros de propósito: passam quando a barreira os reprova.

A suíte não abre janela nem dispositivo de som. Mudou o código da janela? Diga no relato que ela não
foi conferida, ou peça ao usuário para abri-la.

## Jogo (2.0)

A 3.0 ainda não abre jogos; estes comandos usam o executável da `main`.

```sh
python3 tools/adam.py check ../adam-jogos/nome --shot
```

Desenha a abertura, antes do primeiro passo, como a janela faz (`first_frame` no relatório). Joga `smoke.jsonl` e as fitas de `fitas/`, refaz a segunda metade a partir de um save, compara os estados quadro a quadro, confere
`expected.json` e salva a captura em uma pasta nova. Abra a imagem: o código de saída zero não avalia
a aparência. Para ver a partida toda numa imagem: `python3 tools/movie.py PASTA build/folha.png --every 60`.
Com Visual Studio, passe `--exe build/Release/adam.exe`.

## Provar que o teste pega o erro

Quando a mudança criar uma regra ou expectativa nova, confirme que ela falha quando deve: copie o jogo
para `build/`, estrague um valor (por exemplo, `"frame": -1` em `expected.json`) e rode `check` na
cópia. O relatório deve apontar esse campo.

## Relatar

Guarde a pasta da primeira falha e use outra na nova tentativa. Informe o comando, o observado, o
esperado e o que só uma pessoa pode avaliar.
