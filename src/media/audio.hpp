#pragma once
#include "core/json.hpp"
#include <SDL3_mixer/SDL_mixer.h>
#include <fstream>
#include <map>
#include <vector>

namespace adam {
// Toca os pedidos de s.sounds com o SDL_mixer. Sem dispositivo, o som avança junto com os
// quadros e pode ser gravado num WAV.
class Audio {
  MIX_Mixer *mixer = nullptr;
  std::map<std::string, MIX_Audio *> clips; // por nome de arquivo
  std::map<std::string, MIX_Audio *> tones; // por parâmetros
  std::map<std::string, float> gains;       // por grupo
  std::vector<MIX_Track *> tracks;
  std::ofstream wav;
  size_t recorded = 0;
  fs::path assets;
  bool device = false;
  MIX_Audio *clip(const std::string &key);
  MIX_Audio *tone(const J &sound);
  void play(const J &sound);
  void header();

public:
  // speakers abre o dispositivo padrão; record não vazio grava a trilha.
  Audio(fs::path assets, bool speakers, const fs::path &record);
  ~Audio();
  Audio(const Audio &) = delete;
  Audio &operator=(const Audio &) = delete;
  // Os sons deste quadro. Pedido errado é erro mesmo sem alto-falante.
  void step(const J &state);
  void silence();
};
} // namespace adam
