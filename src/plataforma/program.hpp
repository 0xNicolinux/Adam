#pragma once
#include <string>
#include <vector>

#include "base/error.hpp"

namespace adam {

// O que outro programa disse e como terminou: 0 é sem erro.
struct ProgramOutput {
  int code = 0;
  std::string text;
};
// Roda um programa sem janela e espera ele terminar. words começa pelo caminho dele, em UTF-8.
[[nodiscard]] Result<ProgramOutput> runProgram(const std::vector<std::string>& words);
// A pasta em que está o executável da engine, com a barra no fim. Vazia se o sistema não diz.
[[nodiscard]] std::string programFolder();

}  // namespace adam
