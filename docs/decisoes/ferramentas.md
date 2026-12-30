# Ferramentas

Tudo sai do mesmo executável, sem instalar mais nada.

```sh
adam --new ../meu        # projeto vazio que já roda: chão, luz e uma bola que anda
adam ../meu --check      # confere; com --shots PASTA, grava começo, meio e fim de cada fita
adam ../meu --agent      # joga por texto
```

## Conferir

Cada arquivo de `tapes/` é uma partida gravada, um JSON por linha:

```json
{"steps":60,"input":{"steer":1}}
{"expect":{"state.score":3,"hero.at.x":{">=":10}}}
```

`--check` joga todas, olha cada `expect` no ponto em que ele está, volta a uma foto do meio e refaz a segunda metade. Se ela sair diferente, algo que muda está fora do estado. Depois, lê cada `*.scene.luau` da pasta e os arquivos que ela cita. O código de saída é 1 se algo falhou.

- **Sem fita**, o jogo anda 600 quadros parado.
- **O que não confere:** se a imagem está bonita, o som e o que uma tela mostra.

## Inspetor

Na janela, F1 abre um painel por cima do jogo: quanto cada parte custa no processador e na placa, os objetos, com filtro por nome ou componente, e os campos do que foi clicado. F2 pausa e F3 anda um passo. F5 recomeça a partida, com o painel aberto ou não. `--inspect state` já abre nele, também sem janela com `--shot`. Ele só lê: para mudar um valor, mude o arquivo com o jogo aberto.

## Jogar por texto

Um pedido por linha, uma resposta por linha, e a partida fica aberta entre eles:

```json
{"steps":600,"input":{"steer":1},"until":{"state.phase":"won"},"get":["state.hero.at","state.score"]}
{"frame":212,"steps":212,"reached":true,"get":{"state.hero.at":[8.2,0.5,0.0],"state.score":3.0}}
```

- `steps` anda até tantos quadros com `input` apertado; `until` para antes, quando valer.
- `get` lê valores, `list` lista os objetos com um componente, `shot` grava a imagem e `save`, a foto.
- Um pedido mal escrito responde `{"error": ...}` antes de andar. Um nome errado em `get` ou `list` só aparece no fim: os `steps` já andaram, e a resposta traz `error` junto com o resto. Um erro nas regras encerra a partida.

**Os nomes:** `state.campo`; `state.hero.at` para o que as regras guardaram em `state`; `wall.at` para uma peça de cena com `called = "wall"`; ou `#12.campo` para o objeto da lista. Um campo que aponta outro objeto pode continuar: `state.boat.at.x`.

**Para escrever uma fita sem adivinhar,** dirija por um script e guarde o que deu certo. Este anda até um lugar, em um jogo com `steer` e `push`:

Em um menu, `"press":"right"` aperta uma tecla da tela (`up`, `down`, `left`, `right` ou `confirm`), `"click":[640,360]` clica e `"point":[640,360]` só passa o ponteiro, em pixels da imagem de `shot`. Passam pelo mesmo caminho da janela, então servem para conferir um menu com teclado e com mouse.

```python
import json, subprocess
jogo = subprocess.Popen(["adam", "PASTA", "--agent"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
fita = []
def pede(**pedido):
    print(json.dumps(pedido), file=jogo.stdin, flush=True)
    fita.append({k: pedido[k] for k in ("steps", "input") if k in pedido})
    return json.loads(jogo.stdout.readline())
def vai(x, z):
    aqui = pede(steps=1, input={}, get=["state.hero.at"])["get"]["state.hero.at"]
    while abs(x - aqui[0]) + abs(z - aqui[2]) > 0.3:
        aqui = pede(steps=5, input={"steer": max(-1, min(1, x - aqui[0])), "push": max(-1, min(1, z - aqui[2]))},
                    get=["state.hero.at"])["get"]["state.hero.at"]
```

No fim, grave cada item de `fita` em uma linha de `tapes/win.jsonl` e acrescente os `expect`.

O texto digitado também é uma ação: `{"input":{"name":"Bia"}}`.

## Entregar um jogo

```sh
adam ../meu --pack ../entrega --name "Maré Alta"
```

Sai uma pasta com o executável, que tem o nome do jogo, os arquivos dele em `jogo/`, `licencas.txt` e `criar atalho`, que põe o jogo no menu do sistema (e, com `--remover`, tira). Os shaders já vão compilados e as imagens grandes, comprimidas: a Adam abre todas as cenas e joga as fitas de `tapes/` para achar o que falta. Quem joga não precisa instalar nada.

- **Ficam de fora** as fitas, `README.md`, arquivos escondidos, `.py` e os projetos de `.blend`, `.psd` e `.kra`.
- **Para o Windows,** a partir do Linux: `--with adam.exe`, com o executável de uma versão da Adam para ele. O terminal preto não abre junto.
- **Para outras distribuições do Linux:** `--with build/linux/adam`, que sai de `scripts/linux.sh` ou vem no pacote da engine. Ele abre no Ubuntu 24.04 e no que for mais novo. O executável que você compilou só abre em sistemas tão novos quanto o seu.
- **`icon.png`** na pasta do jogo é o ícone da janela, do atalho e do `.exe`.
- **As regras vão compiladas,** sem o texto nem os comentários, e só o executável do jogo as abre. Não é uma tranca: o código compilado do Luau ainda pode ser desmontado, e nomes e falas aparecem dentro dele. As imagens, os sons e os modelos vão abertos.
- O jogo entregue não tem inspetor, não olha os arquivos e mostra um erro em uma caixinha.

**Fora por enquanto:** assinatura digital, que é paga (sem ela, o Windows avisa que não conhece o autor), e um instalador que copie os arquivos: a pasta já é o jogo.

`scripts/pacote.py` monta o pacote da própria engine, com o compilador de shaders e a documentação.

**Conferido em 26/12/2026:** o pacote do Linux, no Ubuntu 24.04, Debian 13 e Fedora 43, em contêineres com a placa de verdade; o do Windows, no Wine, com acento no nome. As imagens batem com as daqui. **Não conferido:** um Windows de verdade, e nele o `criar atalho.bat`.
