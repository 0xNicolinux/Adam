#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace adam {

// Resumo de 64 bits (FNV-1a), igual em qualquer sistema. Serve para comparar e achar
// arquivo estragado, não para segurança.
[[nodiscard]] constexpr std::uint64_t hashBytes(std::span<const std::byte> bytes) {
  std::uint64_t hash = 0xcbf29ce484222325U;
  for (const std::byte b : bytes) hash = (hash ^ static_cast<std::uint8_t>(b)) * 0x100000001b3U;
  return hash;
}

// O mesmo para uma lista longa, oito bytes de cada vez: vários MB por milissegundo.
[[nodiscard]] inline std::uint64_t hashLong(std::span<const std::byte> bytes) {
  std::uint64_t hash = 0xcbf29ce484222325U ^ bytes.size();
  for (; bytes.size() >= sizeof(std::uint64_t); bytes = bytes.subspan(sizeof(std::uint64_t))) {
    std::uint64_t word = 0;
    std::memcpy(&word, bytes.data(), sizeof(word));
    hash = (hash ^ word) * 0x9e3779b97f4a7c15U;
    hash ^= hash >>
            32U;  // a multiplicação só leva para cima: sem isto, os bits altos de uma palavra se perderiam
  }
  return hash ^ hashBytes(bytes);
}

}  // namespace adam
