#pragma once
#include <map>
#include <string>

namespace adam {

// Um texto em uma língua. one é a forma do singular; vazia, a frase é uma só. {n} vira o número.
struct Phrase {
  std::string one, other;
};

// Os textos de um jogo em uma língua, pela chave, como "menu.play".
struct Texts {
  std::string language;  // como "pt" ou "pt-BR"
  std::map<std::string, Phrase, std::less<>> phrases;
};

}  // namespace adam
