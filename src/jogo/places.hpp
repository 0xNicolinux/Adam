#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// Um objeto pelo nome: "state", "#12", que é o lugar 12, ou o called de uma peça.
[[nodiscard]] std::optional<EntityId> findObject(const World& world, std::string_view word);
// O contrário: o melhor nome que ele tem.
[[nodiscard]] std::string nameOf(const World& world, EntityId id);

// O que um objeto tem, com os valores escritos, para uma pessoa ler.
struct Listed {
  std::string component;
  std::vector<std::pair<std::string, std::string>> fields;
};
[[nodiscard]] std::vector<Listed> listed(const World& world, EntityId id);

}  // namespace adam
