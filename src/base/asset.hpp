#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"

namespace adam {

// Lê um arquivo da pasta do jogo. Quem conhece o disco é o app.
using ReadAsset = std::function<Result<std::string>(const std::string& name)>;

// Os arquivos da pasta do jogo que combinam com um nome que tem um *, em ordem: "objetos/*.glb".
using ListAssets = std::function<std::vector<std::string>(const std::string& pattern)>;

// Guarda de uma vez para a outra o que demora a ser feito. key resume a origem: se ela mudou, find não acha.
// Várias threads podem usar ao mesmo tempo.
struct Stash {
  std::function<std::optional<std::string>(const std::string& name, std::uint64_t key)> find;
  std::function<void(const std::string& name, std::uint64_t key, std::span<const std::byte> bytes)> keep;
};

}  // namespace adam
