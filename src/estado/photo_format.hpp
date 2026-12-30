#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>

namespace adam {

// Foto: cabeçalho e, em seguida, a lista de componentes, quadro, sorteio, objetos, lugares livres, textos,
// colunas, toques e o anexo da física. Números em ordem little-endian, a de todas as máquinas em que a Adam
// roda.
static_assert(std::endian::native == std::endian::little);

struct PhotoHeader {
  static constexpr std::uint32_t expectedMagic = 0x54464441;  // "ADFT"
  static constexpr std::uint32_t expectedVersion = 4;
  std::uint32_t magic = expectedMagic;
  std::uint32_t version = expectedVersion;
  std::uint64_t schema = 0;
  std::uint64_t body = 0;  // resumo de tudo o que vem depois do cabeçalho
};
static_assert(sizeof(PhotoHeader) == 24);

}  // namespace adam
