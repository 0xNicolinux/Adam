# Criar e revisar jogos

> **Descreve a 2.0**, que está na branch `main`. A 3.0 está sendo reescrita: veja o [plano](plano-3.0.md).

Execute os comandos na raiz, com a engine [compilada](../README.md#compilar). Os jogos ficam **fora deste repositório**, por exemplo em `../adam-jogos/`. Só testes descartáveis vão em `build/`.

## Comece pelo briefing

Jogo novo depende das respostas do usuário sobre estilo, direção de arte, inspirações, escopo, controles e assets. O passo a passo está na skill [adam-briefing](../.agents/skills/adam-briefing/SKILL.md).

```sh
python3 tools/brief.py perguntas                      # o que perguntar
python3 tools/brief.py modelo build/briefing.json     # preencher com as respostas
python3 tools/brief.py conferir build/briefing.json   # o que ainda falta
```

`adam.py new` exige `--brief` e copia o briefing para o jogo. `--sem-briefing` existe só para testes da própria engine.

## Escolha um modelo

Os modelos entregam **mecânica**. Todos têm fim, reinício, fita de teste e expectativa, e a arte é provisória de propósito: refaça `theme` em scene.json e o draw.lua conforme o briefing.

| --template | Base para |
|---|---|
| basico | começar do zero (é o padrão) |
| platformer | salto, dash, parede, rampas, balsa, coleta, fases em mapa de texto, câmera |
| chefe | luta em duas fases: golpes, esquiva, projéteis, impacto |
| shooter | ação vista de cima, ondas, mira no mouse, partículas |
| tactics | turnos, quebra-cabeça em grade, roguelike |
| narrativa | histórias com escolhas, visual novel, quiz |
| cartas | cartas, tabuleiro, arrastar e soltar |
| torres | defesa de torres, loja, ondas e rotas |

```sh
python3 tools/adam.py new ../adam-jogos/meu-jogo --template platformer --brief build/briefing.json
python3 tools/adam.py check ../adam-jogos/meu-jogo --shot
```

## Conferir

O `check` desenha a abertura antes do primeiro passo, como a janela faz, e joga `smoke.jsonl` do começo ao fim. Ao mesmo tempo, joga metade, salva, continua a partir do save em outro processo e compara todos os quadros. No final confere `expected.json`. Assim ele pega sorteio fora do estado, variável esquecida fora de `s` e regra que não chega ao fim.

| Arquivo do jogo | Conteúdo |
|---|---|
| smoke.jsonl | uma linha por ação: `{"steps":60,"input":{"right":true}}` |
| expected.json | condições no fim: `{"phase":"won","entities.hero.x":{"min":400,"max":600}}` |
| fitas/nome.jsonl e fitas/nome.json | outras partidas, cada uma com a sua condição: vitória, derrota, um caso difícil |

Aceita várias pastas (`check ../adam-jogos/*`) e joga até metade dos núcleos em fitas simultâneas; `--jobs N` muda o limite. Com mais de uma fita, cada uma ganha uma subpasta e uma linha de resultado.

A pasta de saída traz `report.json` (resultado e primeira falha), `trace.jsonl` (entrada e estado de cada quadro), `state.json` e, com `--shot`, `review.png`. Passar no `check` não avalia aparência nem diversão: abra a captura, e deixe a avaliação final com uma pessoa.

Mudou uma regra? Atualize a fita e a expectativa para descrever o resultado novo. Não afrouxe a expectativa para esconder um defeito.

## Jogar sem janela

Uma fita inteira de uma vez:

```sh
build/adam ../adam-jogos/nome --headless --replay ../adam-jogos/nome/smoke.jsonl --frames 425 --shot build/q425.png
```

| Opção | Efeito |
|---|---|
| --replay fita · --record fita | joga · grava uma fita |
| --frames N | para no quadro N (sem fita, o padrão é 600) |
| --trace arquivo | entrada e estado de cada quadro |
| --digest arquivo | um número por campo do estado, a cada quadro: compara partidas sem guardar tudo |
| --load · --save | começa de um save · salva no fim |
| --shot · --scale N | captura .png ou .bmp · N vezes maior |
| --live | no palco, captura como a janela, com a história entre quadros |
| --wav | grava o som |
| --persist | onde ler e gravar `s.persist` |
| --times | na janela, grava em `.csv` quanto cada quadro demorou, em ms: regras, desenho e apresentação. Com `--replay`, a fita toca na janela e ela fecha no fim |

Ou comando a comando, com `--agent`. Cada linha responde uma linha; chaves podem ser combinadas e agem nesta ordem: load, reload, steps, save, shot, get.

| Chave | Efeito |
|---|---|
| steps, input | avança N quadros com essas entradas |
| until | para antes de completar `steps` se o estado bater: `{"phase":"won"}`; responde `reached` |
| get | responde só esses campos: `["entities.hero.x","score"]` |
| load, save, shot | caminhos de arquivo |
| reload | relê regras, desenho e arte, sem perder o estado |
| profile | mede regras e desenho em ms, por quadro, na placa de vídeo |

Sem `until`, `get` ou `profile`, a resposta é o estado completo. Um comando errado responde `{"error":...}` e a sessão continua; o código de saída final é 1. Caminhos aceitam o `id` da entidade ou a posição, a partir de 1.

## Investigar uma falha

```sh
python3 tools/adam.py changes build/review-x/trace.jsonl entities.hero.x   # quando o campo mudou
printf '%s\n' '{"load":"build/ponto.json","steps":1,"input":{"action":true},"shot":"build/a.png"}' | build/adam ../adam-jogos/nome --agent
python3 tools/movie.py ../adam-jogos/nome build/nome.png --every 60        # folha: um quadro por segundo numa imagem
python3 tools/movie.py ../adam-jogos/nome build/nome.mp4                   # vídeo com som
```

A folha e o vídeo usam ffmpeg e dividem o desenho entre os núcleos. Guarde a pasta da primeira falha e use outra na tentativa seguinte.

## Assets

```sh
python3 tools/install_assets.py --list                 # pacotes CC0 da Kenney
python3 tools/asset.py find coin --kind audio
python3 tools/asset.py add "caminho/listado" --game ../adam-jogos/meu-jogo --name moeda
```

O recurso vai para `assets/` com origem e licença em `assets/CREDITOS.md`. Mais em [assets](assets.md) e [direção de arte](direcao-de-arte.md).

## Abrir a janela

`build/adam ../adam-jogos/nome`. Agentes só abrem janelas quando o usuário pede. Um erro nas regras ou no desenho aparece na própria janela; corrija o arquivo e aperte F5.
