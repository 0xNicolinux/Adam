#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

namespace adam {

// Resumo de 64 bits (FNV-1a), igual em qualquer sistema. Serve para comparar e achar
// arquivo estragado, não para segurança.
[[nodiscard]] constexpr std::uint64_t hashBytes(std::span<const std::byte> bytes) {
  std::uint64_t hash = 0xcbf29ce484222325U;
  for (const std::byte b : bytes) hash = (hash ^ static_cast<std::uint8_t>(b)) * 0x100000001b3U;
  return hash;
}

}  // namespace adam
