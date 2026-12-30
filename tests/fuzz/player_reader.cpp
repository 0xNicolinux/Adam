#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "jogo/player.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto read = adam::readPlayer("dados", {reinterpret_cast<const char*>(data), size});
  if (read && !adam::readPlayer("dados", adam::writePlayer(*read))) std::abort();
  return 0;
}
