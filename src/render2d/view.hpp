#pragma once
#include "audio/mixer.hpp"
#include "audio/synth.hpp"
#include "canvas.hpp"
#include <SDL3/SDL.h>

namespace adam {
// Janela (ou superfície em CPU), desenho e som do runtime 2D.
struct View {
  SDL_Window *w = nullptr;
  SDL_Surface *surface = nullptr;
  SDL_Renderer *r = nullptr;
  int selected = 0;
  bool play;
  Canvas canvas;
  std::unique_ptr<text::Fonts> fonts; // telas da própria engine
  audio::Mixer mixer;
  audio::Speaker speaker;
  audio::ToneSynth synth;

  View(bool head, bool play, const std::string &dir, const J &scene);
  ~View();
  // Sons de arquivo (s.sounds) e sintetizados (s.sound, s.tone) do passo.
  void sounds(const J &state);
  void draw(const J &state, bool paused);
  // Grava o quadro atual em PNG ou BMP, conforme a extensão.
  void snap(const std::string &path);
};
} // namespace adam
