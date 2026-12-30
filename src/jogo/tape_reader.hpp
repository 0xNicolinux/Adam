#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/world.hpp"
#include "script/script.hpp"

namespace adam {

// Uma partida gravada: o que foi apertado, e por quantos passos.
class Tape {
 public:
  static constexpr std::uint64_t maxSteps = 100'000'000;

  // Um JSON por linha: {"steps":60,"input":{"right":true}}, ou {"expect":{"state.score":3}}, o que tem de
  // valer naquele ponto. Só adam --check olha os expect.
  static Result<Tape> read(const std::string& file, std::string_view text);

  [[nodiscard]] std::uint64_t steps() const { return segments_.empty() ? 0 : segments_.back().end; }
  [[nodiscard]] std::size_t expectations() const { return expected_.size(); }
  // O que esta fita esperava deste quadro e não vale, com o lugar dela. Vazio se está tudo certo.
  [[nodiscard]] Result<std::string> unmet(const World& world) const;
  // Depois do fim da fita, nada está apertado.
  [[nodiscard]] const Input& at(std::uint64_t frame) const;

 private:
  struct Segment {
    std::uint64_t end;
    Input input;
  };
  struct Expected {
    std::uint64_t frame;
    int line;
    std::string wanted;  // em JSON
  };
  std::string file_;
  std::vector<Segment> segments_;
  std::vector<Expected> expected_;
  Input nothing_;
};

// Só o input, como em uma linha da fita.
[[nodiscard]] Result<Input> readTapeInput(std::string_view text);

}  // namespace adam
