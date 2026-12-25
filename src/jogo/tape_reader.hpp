#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "script/script.hpp"

namespace adam {

// Uma partida gravada: o que foi apertado, e por quantos passos.
class Tape {
 public:
  static constexpr std::uint64_t maxSteps = 100'000'000;

  // Um JSON por linha: {"steps":60,"input":{"right":true}}
  static Result<Tape> read(const std::string& file, std::string_view text);

  [[nodiscard]] std::uint64_t steps() const { return segments_.empty() ? 0 : segments_.back().end; }
  // Depois do fim da fita, nada está apertado.
  [[nodiscard]] const Input& at(std::uint64_t frame) const;

 private:
  struct Segment {
    std::uint64_t end;
    Input input;
  };
  std::vector<Segment> segments_;
  Input nothing_;
};

}  // namespace adam
