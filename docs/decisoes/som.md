# Som

- **As regras pedem, o app toca.** `play("splash.wav", {...})` é um som solto; o componente `sound` é um que dura, como música ou motor. Os dois são estado ou saem dele: a partida é a mesma sem dispositivo de som, e `--sound arquivo.wav` grava o que ela tocaria.
- **A mixagem é nossa.** O miniaudio só abre o dispositivo e lê os arquivos. Volume por canal, distância, abafamento, eco e a troca de música no compasso são contas curtas, e assim a gravação para teste é idêntica à que se ouve.
- **WAV, FLAC e MP3.** Ogg fica de fora: o leitor que acompanha o miniaudio, o stb_vorbis, tem falhas de memória conhecidas e sem correção, e um jogo pode abrir arquivo dos outros.
- **Quatro componentes, nenhum objeto escondido:** `sound`, `hearing` (o eco e o abafamento do lugar), `options` (volumes de quem joga) e `panel`, em [services.cpp](../../src/estado/services.cpp).
- **O teto fica 1 dB abaixo do fim da escala:** entre duas amostras a onda sobe um pouco mais que elas, e o aparelho distorceria.
- **`evenSound` é do aparelho de quem joga, não do jogo:** um compressor na saída, para fone ruim ou casa dormindo. O jogo mixa com contraste e não precisa de uma segunda mixagem.

**Não conferido:** ninguém ouviu um dispositivo de verdade; os testes leem a gravação.
