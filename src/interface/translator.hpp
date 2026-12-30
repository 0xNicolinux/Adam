#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "estado/texts.hpp"

namespace adam {

// Troca [chave] pelo texto da língua de quem joga, e escreve números como ela.
class Translator {
 public:
  void speak(Texts texts) { texts_ = std::move(texts); }
  [[nodiscard]] const std::string& language() const { return texts_.language; }

  // O texto com cada [chave] trocada; o que está em {{ }} fica como está. missing recebe a primeira chave que
  // não existe. Um jogo sem textos pode usar colchetes à vontade.
  [[nodiscard]] std::string translate(std::string_view text, std::optional<std::string>& missing) const;
  // A frase certa para um número: "1 onda", "3 ondas". Vazio se a chave não existe.
  [[nodiscard]] std::optional<std::string> count(std::string_view key, double number) const;
  // "1.234,5" em português, "1,234.5" em inglês. Sem decimals, só as casas que o número tem, até três.
  [[nodiscard]] std::string number(double value, std::optional<int> decimals = {}) const;

 private:
  Texts texts_;
};

}  // namespace adam
