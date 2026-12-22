#pragma once
#include <SDL3/SDL_audio.h>

// Bipes e efeitos sintetizados de s.sound e s.tone, sem arquivos.
namespace adam::audio {
// Saída mono de 48 kHz no dispositivo padrão. Sem dispositivo, fica muda.
class Speaker {
  SDL_AudioStream *stream = nullptr;

public:
  Speaker() = default;
  ~Speaker() { close(); }
  Speaker(const Speaker &) = delete;
  Speaker &operator=(const Speaker &) = delete;
  void open();
  // Chame antes de SDL_Quit.
  void close();
  explicit operator bool() const { return stream; }
  int queued() const;
  void put(const float *samples, int count);
};

// 2D: bipe curto em hz e tom contínuo, um bloco por passo.
class ToneSynth {
  double phase = 0;
  int effect = 0, remaining = 0;

public:
  void step(Speaker &speaker, int hz, double tone);
};

// 3D: explosão ruidosa ou bipe descendente.
void burst(Speaker &speaker, bool blast, int hz);
} // namespace adam::audio
