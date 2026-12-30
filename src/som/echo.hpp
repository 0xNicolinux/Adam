#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace adam {

// O eco de um lugar fechado: oito atrasos que se alimentam uns dos outros e perdem o agudo a cada volta.
class Echo {
 public:
  Echo();
  // Em quantos segundos ele cai a um milésimo.
  void length(float seconds);
  // Entra o som mandado para o eco e soma a out só o que volta dele.
  void run(float left, float right, float& outLeft, float& outRight);

 private:
  static constexpr std::size_t count = 8;
  struct Line {
    std::vector<float> memory;
    std::size_t at = 0;
    float keep = 0, dull = 0;
  };
  std::array<Line, count> lines_;
  float seconds_ = 0;
};

}  // namespace adam
