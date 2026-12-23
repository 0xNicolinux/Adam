#pragma once
#include "core/json.hpp"
#include <SDL3_mixer/SDL_mixer.h>
#include <fstream>
#include <map>
#include <memory>
#include <vector>

namespace adam {
struct Bus;    // um grupo: volume, abafamento, eco e redução momentânea
struct Master; // soma dos grupos: reverberação e limite de volume

// Toca s.sounds (pedidos do passo), s.loops (o que deve estar tocando) e s.mix (grupos) com o
// SDL_mixer. Sem dispositivo, o som avança junto com os quadros e pode ser gravado num WAV.
class Audio {
  struct Layer { // uma faixa de um laço de s.loops
    MIX_Track *track = nullptr;
    float now = 0, pan = 0;
  };
  struct Loop {
    std::map<std::string, Layer> layers;
    std::string group;
    float fade = .5f;
    bool gone = false;
  };
  MIX_Mixer *mixer = nullptr;
  std::map<std::string, MIX_Audio *> clips; // por nome de arquivo
  std::map<std::string, MIX_Audio *> tones; // por parâmetros
  std::unique_ptr<Master> master;
  std::map<std::string, std::unique_ptr<Bus>> buses; // por grupo
  std::vector<MIX_Track *> tracks, idle; // sons avulsos · faixas livres dos laços
  std::map<std::string, Loop> loops;
  std::map<std::string, std::vector<std::pair<MIX_Track *, unsigned long>>> voices;
  std::vector<std::string> started; // sons já pedidos neste passo
  std::map<std::string, size_t> last; // última variação sorteada
  std::uint32_t dice = 1;
  unsigned long steps = 0;
  std::ofstream wav;
  size_t recorded = 0;
  fs::path assets;
  bool device = false;
  MIX_Audio *clip(const std::string &key);
  MIX_Audio *tone(const J &sound);
  void play(const J &sound);
  void follow(const J &state);
  Bus &bus(const std::string &group);
  double roll(); // -1 a 1, só para variar o som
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
