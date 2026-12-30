# miniaudio

- Versão: 0.11.26
- Licença: domínio público (Unlicense) ou MIT-0, à escolha
- Motivo: abre o dispositivo de som em cada sistema e lê WAV, FLAC e MP3, em um arquivo só.

Só usamos o dispositivo e os leitores. A mixagem, o eco e o limitador são nossos, em `src/som`, para a mesma partida dar sempre as mesmas amostras e poder ser gravada sem dispositivo.

Ogg fica de fora: o leitor que acompanha a miniaudio (stb_vorbis) não é mantido e tem falhas de memória conhecidas com arquivos estragados.

Origem: https://github.com/mackron/miniaudio
