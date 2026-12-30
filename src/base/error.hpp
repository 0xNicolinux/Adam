#pragma once
#include <expected>
#include <string>

namespace adam {

// Erro que chega a quem faz o jogo: diz o que houve e, quando vem de um arquivo, onde.
struct Error {
  std::string message;
  std::string file = {};
  int line = 0;

  // "arquivo:linha: mensagem", só com as partes conhecidas.
  [[nodiscard]] std::string text() const;
};

template <class T>
using Result = std::expected<T, Error>;

}  // namespace adam
