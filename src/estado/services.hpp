#pragma once
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// O que as regras pedem ao resto da engine: sons, telas, opções de quem joga e vibração. Como tudo, é só
// estado: quem atende é o app, e as regras rodam iguais sem ele.
[[nodiscard]] std::vector<ComponentSpec> serviceComponents();

// Um campo da engine no objeto state.
template <class T>
[[nodiscard]] T stateField(const World& world, std::string_view name) {
  const auto field = world.schema().field(name);
  if (!field) throw std::logic_error("faltam os componentes da engine");
  return world.read<T>(world.state(), *field);
}
[[nodiscard]] inline std::string stateText(const World& world, std::string_view name) {
  return std::string(world.text(stateField<TextId>(world, name)));
}

}  // namespace adam
