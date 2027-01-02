#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "som/echo.hpp"
#include "som/sound_reader.hpp"

namespace adam {

enum class Channel : std::uint8_t { effects, music, voice };

// Como um som soa agora.
struct Tone {
  Channel channel = Channel::effects;
  float loudness = 1, pitch = 1, muffle = 0, echo = 0;
  float left = 1, right = 1;  // quanto chega a cada ouvido
  bool narrow = false;        // vem de um ponto: os dois lados do arquivo viram um
};

// Um som que dura enquanto estiver na lista de Mixer::hold().
struct Held {
  std::uint64_t id = 0;
  std::shared_ptr<const Recording> clip;
  Tone tone;
  bool repeats = true;
  float fade = 0.1F;  // segundos
  float bar = 0;      // segundos do compasso; 0 = muda na hora
};

struct RoomSound {
  float echo = 0, length = 1.2F, muffle = 0;
  float volume = 1;
  bool even = false;                          // aproxima o baixo do alto, para ouvir de noite
  std::array<float, 3> channels = {1, 1, 1};  // na ordem de Channel
};

// Soma os sons. Só faz contas: não conhece arquivo, dispositivo nem relógio, e a mesma entrada dá as mesmas
// amostras.
class Mixer {
 public:
  void hold(std::vector<Held> wanted);
  void cue(std::shared_ptr<const Recording> clip, const Tone& tone);
  void room(const RoomSound& room) { room_ = room; }

  // Dois lados intercalados, de -1 a 1.
  void render(std::span<float> out);

 private:
  struct Voice {
    std::uint64_t id = 0;  // zero: som solto
    std::shared_ptr<const Recording> clip;
    Tone tone, next;  // next espera o compasso
    double at = 0;
    bool repeats = false, waiting = false, leaving = false, changed = false, over = false;
    float fade = 0.1F, bar = 0;
    float level = 0;              // a entrada e a saída, de 0 a 1
    std::array<float, 3> gain{};  // esquerda, direita e eco, já suavizados
    std::array<float, 4> dull{};  // memória do abafamento
    bool fresh = true;
  };

  void update(Voice& voice, Held& wanted);
  // Quantas amostras até a próxima divisa do compasso deste som.
  [[nodiscard]] std::uint64_t untilBar(const Voice& voice) const;
  void turnBar(Voice& voice);
  void block(std::span<float> out);
  // O ganho que iguala o que soa neste bloco.
  [[nodiscard]] float evened(std::span<const float> out) const;
  void add(Voice& voice, std::span<float> out, std::span<float> sent);

  std::vector<Voice> voices_;
  RoomSound room_;
  Echo echo_;
  std::uint64_t now_ = 0, origin_ = 0;
  float evened_ = 1;   // o último ganho de RoomSound::even
  float pressed_ = 0;  // quanto o limitador segura
};

}  // namespace adam
