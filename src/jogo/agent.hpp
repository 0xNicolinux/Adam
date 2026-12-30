#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "estado/world.hpp"
#include "script/script.hpp"

namespace adam {

// Um pedido de quem joga por texto, um JSON por linha:
//   {"steps":60,"input":{"right":true},"until":{"state.phase":"won"},"get":["hero.at"],"list":"boat",
//    "shot":"a.png","save":"a.foto"}
// Em uma tela com grabs, "press":"right" aperta uma tecla dela, "click":[x,y] clica e "point":[x,y] só leva o
// ponteiro, em pixels da imagem de shot.
class Order {
 public:
  static Result<Order> read(std::string_view line);

  std::uint64_t steps = 0;
  Input input;
  std::string shot, save, press;
  std::optional<std::array<float, 2>> click, point;
  // O que se esperava em until já vale. Sem until, nunca.
  [[nodiscard]] Result<bool> reached(const World& world) const;
  // A resposta, também em uma linha. walked é quantos passos foram dados.
  [[nodiscard]] std::string answer(const World& world, std::uint64_t walked) const;

 private:
  struct Asked;
  std::shared_ptr<const Asked> asked_;
};
[[nodiscard]] std::string answerTo(const Error& error);

}  // namespace adam
