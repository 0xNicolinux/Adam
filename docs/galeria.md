# Galeria local de assets

Em uma máquina nova, `python3 tools/install_assets.py` baixa os pacotes CC0 da Kenney listados em tools/packs.json, confere o SHA-256 e os extrai em `$ADAM_ASSETS`, em `~/Projetos/BrainAssets` se existir, ou em `~/.local/share/adam/assets`.

Abra `~/Projetos/BrainAssets/index.html` no navegador. A página funciona por arquivo local, sem servidor, conexão à internet ou bibliotecas web externas. Os arquivos de mídia permanecem na biblioteca. Mantenha o HTML ao lado das pastas `packs/` e `local/`.

- Pesquise termos do nome, da extensão, do caminho ou da descrição do pacote. A busca ignora acentos e caixa. Exemplo de consulta combinada: `palm png`.
- Combine origem, tipo, projeto ou pacote e indicação de licença. Use **Limpar** para restaurar a lista. A galeria exibe 36 resultados por página.
- As imagens em formatos compatíveis de até 16 MiB têm prévia sob demanda. Os demais arquivos mostram a extensão. Modelos 3D aparecem com seus caminhos. A página não carrega as malhas.
- Acione o reprodutor de áudio para ouvir um arquivo. O início de uma faixa pausa as demais. O suporte ao formato depende do navegador.
- **Copiar caminho** fornece o endereço absoluto para uso pelo agente ou pela ferramenta de importação. Se o navegador bloquear a área de transferência, copie o texto da caixa aberta.

## Atualizar

Na raiz da Adam, execute `python3 tools/gallery.py` após importar, mover ou baixar assets. A opção `--root /caminho/BrainAssets` permite escolher outra biblioteca. Recrie a página no destino depois de mover o acervo para atualizar os caminhos absolutos.

O gerador lê as linhas de `local.jsonl` criadas por `tools/library.py`, percorre os arquivos extraídos de `packs/` e usa `catalog.json` para identificar os pacotes catalogados. Não extrai arquivos, recalcula hashes ou altera as mídias. Registros locais desatualizados podem apontar para arquivos movidos. A ausência do índice local permite gerar uma galeria apenas de pacotes.

O filtro **CC0 indicada** usa a declaração dos catálogos. Confira o aviso de licença original e a procedência antes de publicar. Um recurso na biblioteca local pode ter restrições.

## Usar um recurso em um jogo

A engine carrega PNG, JPG, WAV, fontes TTF/OTF e glTF. `tools/asset.py` converte o que estiver em outro formato, copia para `assets/` do jogo e anota origem e licença em `assets/CREDITOS.md`.

```bash
python3 tools/asset.py find tree palm --kind modelo
python3 tools/asset.py add "caminho/do/recurso.fbx" --game meu_jogo --name palmeira
```

- Imagens (JPG, WebP, TGA, BMP, TIFF) viram PNG e áudio (OGG, MP3, FLAC) vira WAV PCM. Requer ffmpeg.
- Modelos (GLB, glTF, FBX, OBJ, Blend) passam pelo Blender e saem como GLB com texturas PNG embutidas, limitadas a `--max-texture` (2048). A engine desenha a pose estática, sem animações.
- Texturas que o arquivo de origem não referencia continuam ausentes no resultado.
- Um nome já usado não é sobrescrito. Declare imagens 2D no mapa `assets` de scene.json.
- Licença diferente de CC0 gera um aviso. Confira antes de publicar o jogo.
