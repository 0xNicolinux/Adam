# Assets

> **Descreve a 2.0**, que está na branch `main`. A 3.0 está sendo reescrita: veja o [plano](plano-3.0.md).

Escolha pelo briefing, não pelo que já está à mão. Os pacotes da Kenney têm um estilo próprio; quando destoar, desenhe por código, gere ou peça arte ao usuário.

## Acervo

`python3 tools/install_assets.py` baixa pacotes CC0 da [Kenney](https://kenney.nl) listados em `tools/packs.json`, confere o SHA-256 e extrai em `$ADAM_ASSETS`, em `~/Projetos/BrainAssets` se existir, ou em `~/.local/share/adam/assets`.

`python3 tools/gallery.py` cria um `index.html` para navegar pelo acervo no computador. `tools/library.py` cataloga arquivos pessoais; eles aparecem com o direito `revisar` e não podem ser publicados sem conferir.

## Levar para um jogo

```sh
python3 tools/asset.py find coin gold --kind imagem
python3 tools/asset.py add "caminho/do/recurso.webp" --game ../adam-jogos/nome --name moeda
```

- Imagens viram PNG. WAV, OGG, MP3, FLAC e fontes TTF/OTF são copiados; outros áudios viram WAV. A conversão usa ffmpeg.
- Um nome já usado não é sobrescrito.
- Origem e licença vão para `assets/CREDITOS.md`. Licença diferente de CC0 gera um aviso: confira antes de publicar.

No jogo, o recurso é chamado pelo nome: `image("moeda", x, y)`, `adam.play(s, "moeda")`, `{font="Titulo"}`.

## Folhas de sprites

De um modelo 3D, pelo Blender, em alta resolução ou em pixel art com paleta única e contorno:

```sh
blender -b --factory-startup -P tools/sprites3d.py -- modelo.glb ../adam-jogos/nome/assets/heroi --height 200
blender -b --factory-startup -P tools/sprites3d.py -- modelo.glb ../adam-jogos/nome/assets/heroi --height 46 --clips idle,run --pixel 24 --outline 1a1423
```

Cada animação do modelo vira uma animação da folha. Um nome errado em `--clips` lista as que existem; `--help` mostra giro, luz, ângulos e troca de cor. Fatias e eventos não vêm do 3D: acrescente-os no JSON ou no Aseprite.

Do Aseprite, sem precisar dele instalado:

```sh
python3 tools/aseprite.py heroi.aseprite ../adam-jogos/nome/assets/heroi
```

Os dois gravam PNG e JSON. Quem exporta pelo próprio Aseprite deve usar o formato Array. As funções estão em [api.md](api.md#adam-folhas-de-sprites).
