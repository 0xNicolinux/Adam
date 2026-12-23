# Assets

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
