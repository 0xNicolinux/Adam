# Áudio compartilhado

O alvo C++20 `adam_audio` oferece `adam::audio::Mixer` em `src/audio/mixer.hpp`. Ele usa SDL3 e pode funcionar sem janela e sem dispositivo. Os jogos podem utilizar a API diretamente. O mixer não interpreta eventos Lua ou JSON por conta própria.

## Reprodução

```cpp
#include "audio/mixer.hpp"
using namespace adam::audio;

Mixer mixer;
mixer.loadWav("motor", "assets/motor.wav");
mixer.groupVolume("ambiente", 0.55f);
mixer.masterVolume(0.8f);
if (mixer.open()) {
  auto id = mixer.play("motor", {.group="ambiente", .loop=true,
                                 .source=Point{2,0,8}, .radius=30});
  // Atualizar durante a partida, com o mixer vivo.
  mixer.listener({0,0,2}, 0.f);
  mixer.position(id, {2,0,7});
  mixer.volume(id, 0.9f);
  mixer.pause(id);
  mixer.pause(id, false);
  mixer.stop(id);
  mixer.close();
}
```

Na aplicação, abra o dispositivo uma vez na thread principal e mantenha o objeto vivo durante o jogo. Se `open()` devolver falso, registre `SDL_GetError()` e prossiga sem som. O callback da SDL preenche o dispositivo sob demanda. Feche o mixer antes de `SDL_Quit()`. Fechar o dispositivo mantém a posição das vozes.

- `loadWav` decodifica e converte todo o arquivo para dois canais float a 48 kHz. `loadPCM` recebe um vetor de pares L/R já nesse formato. Substituir ou descarregar um clipe com `unload` encerra as vozes associadas.
- `play` retorna um identificador, ou zero quando as 64 vozes estão ocupadas. Uma chave sem clipe gera `std::out_of_range`. Arquivos inválidos e parâmetros não finitos geram exceções. Consulte `active(id)` para distinguir vozes existentes, inclusive pausadas. Os controles de uma voz expirada devolvem falso.
- Os ganhos de voz, grupo e saída são limitados a 0–1 e multiplicados. A soma final é limitada a ±1. Use grupos como `music`, `sfx` e `ui`. O padrão é `sfx`. `stopGroup` encerra todas as vozes do grupo. Ganho zero permite que o cursor continue avançando.
- Para sons de interface, use `pan` entre −1 e 1. Para fontes no mundo, use `source` ou `position`. A fonte vira mono e sua posição determina o balanço. O ouvinte olha para +Z com eixo Y vertical e yaw em radianos. A distância reduz o volume linearmente até zero em `radius` unidades. Não há oclusão, reverberação ou simulação binaural.
- O mixer armazena os clipes inteiros na memória e sincroniza controles e renderização com um mutex. Prefira carregar os recursos antes da ação. Não há streaming de faixas longas.

## Teste offline

Sem chamar `open()`, passe a `render` um buffer gravável com número par de amostras float. Por exemplo, `std::array<float,1600>` corresponde a 800 quadros estéreo, ou um passo de 1/60 s. O método substitui o conteúdo e avança as vozes. Usá-lo durante a reprodução pelo dispositivo avançaria os cursores duas vezes.

`tests/audio.cpp` gera um WAV temporário, compara amostras, testa controles, espacialização, recarga, limite de vozes e o callback no dispositivo fictício da SDL. Execute `ctest --test-dir build -R '^audio$' --output-on-failure` após compilar.
