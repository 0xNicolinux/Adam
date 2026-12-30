# Assets

## O que a engine abre

| Tipo | Formatos |
|---|---|
| Imagem | PNG. O relevo é um normal map; o acabamento, um PNG como o do glTF |
| Modelo | `.glb`, com texturas dentro, ossos e movimentos. Veja [personagens](decisoes/personagem.md) |
| Som | WAV, FLAC e MP3. Ogg não, por [segurança](decisoes/som.md) |
| Fonte | TTF e OTF, declaradas na tela com `@font-face` |

Imagens com 256 por 256 pontos ou mais, fora pixel art, são [comprimidas](decisoes/desempenho.md) e guardadas em `.adam/`: a primeira abertura demora mais.

## Onde achar

Com licença CC0, livre até para jogos vendidos: [Poly Haven](https://polyhaven.com/license) e [ambientCG](https://docs.ambientcg.com/license/), com modelos, texturas e céus realistas, e [Kenney](https://kenney.nl), com sprites, modelos simples e sons. Guarde a origem e a licença do que usar em um `CREDITOS.md` na pasta do jogo.

## Sprites

De um modelo 3D, pelo Blender, em alta resolução ou em pixel art com paleta única e contorno:

```sh
blender -b --factory-startup -P tools/sprites3d.py -- modelo.glb ../nome/assets/heroi --height 200
blender -b --factory-startup -P tools/sprites3d.py -- modelo.glb ../nome/assets/heroi --height 46 --clips idle,run --pixel 24 --outline 1a1423
```

Do Aseprite, sem precisar dele instalado:

```sh
python3 tools/aseprite.py heroi.aseprite ../nome/assets/heroi --tall 1.8
```

Os dois gravam um PNG e um `.sprite.luau`, com um movimento por animação ou etiqueta. No jogo: `spawn("look", "actor", { model = "assets/heroi.sprite.luau", actorMoves = "heroi.moves.luau" })`. O resto está em [movimento](decisoes/movimento.md).
