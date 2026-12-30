#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// O que fica de uma partida para outra: os campos do componente kept, que o jogo declara, os de options e os
// botões trocados. Vai pelo nome, então sobrevive quando o jogo ganha ou perde campos.
struct PlayerData {
  std::map<std::string, Value, std::less<>> fields;
  std::map<std::string, std::vector<std::string>, std::less<>> buttons;  // por ação, como em buttonsOf()
  bool operator==(const PlayerData&) const = default;
};

Result<PlayerData> readPlayer(const std::string& file, std::string_view text);
[[nodiscard]] std::string writePlayer(const PlayerData& data);

// Do mundo para os dados, e de volta. Um campo de outro tipo, ou que não existe mais, é ignorado.
void collectPlayer(const World& world, PlayerData& data);
void applyPlayer(const PlayerData& data, World& world);

}  // namespace adam
