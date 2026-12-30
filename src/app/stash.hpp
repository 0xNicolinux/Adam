#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "app/folder.hpp"
#include "base/asset.hpp"

namespace adam {

// O que a engine fez para um jogo e demoraria a refazer, em .adam/<kind>/ na pasta dele. Pode ser apagado a
// qualquer hora. Sem key, serve o que houver.
[[nodiscard]] std::optional<std::string> stashed(const Folder& folder, const std::string& kind,
                                                 const std::string& name, std::optional<std::uint64_t> key);
// Se a pasta não deixa gravar, a próxima vez faz de novo.
void stash(const Folder& folder, const std::string& kind, const std::string& name, std::uint64_t key,
           std::span<const std::byte> bytes);

[[nodiscard]] Stash stashFor(const Folder& folder, const std::string& kind);

}  // namespace adam
