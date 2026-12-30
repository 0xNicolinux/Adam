#include "app/icon.hpp"

#include <doctest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include "base/image.hpp"

namespace {

void set(std::string& bytes, std::size_t at, std::uint32_t value, std::size_t size = 4) {
  std::memcpy(&bytes[at], &value, size);
}

std::uint32_t get(std::string_view bytes, std::size_t at, std::size_t size = 4) {
  std::uint32_t value = 0;
  std::memcpy(&value, &bytes[at], size);
  return value;
}

constexpr std::size_t coff = 0x84, optional = coff + 20, sections = optional + 240;

// O menor .exe de 64 bits que serve: o cabeçalho e uma seção vazia.
std::string smallProgram() {
  std::string out(1024, '\0');
  out[0] = 'M';
  out[1] = 'Z';
  set(out, 0x3C, coff - 4);
  set(out, coff + 2, 1, 2);
  set(out, coff + 16, 240, 2);
  set(out, optional, 0x20B, 2);
  set(out, optional + 32, 4096);
  set(out, optional + 36, 512);
  set(out, optional + 56, 8192);
  set(out, optional + 60, 512);
  set(out, sections + 8, 16);
  set(out, sections + 12, 4096);
  set(out, sections + 16, 512);
  set(out, sections + 20, 512);
  return out;
}

adam::Image red() { return {.extent = {.width = 2, .height = 1}, .rgba = {255, 0, 0, 255, 255, 0, 0, 255}}; }

}  // namespace

TEST_CASE("o ícone entra em uma seção nova do .exe, e os recursos dele continuam lá") {
  std::string program = smallProgram();
  REQUIRE(adam::putIcon(program, red()));
  const std::size_t once = sections + 40;
  CHECK(get(program, coff + 2, 2) == 2);
  CHECK(get(program, once + 12) == 8192);
  CHECK(get(program, once + 20) == 1024);
  CHECK(program.size() == 1024 + get(program, once + 16));
  CHECK(get(program, optional + 128) == 8192);
  // Dois tipos: os cinco tamanhos e a lista deles.
  CHECK(get(program, 1024 + 14, 2) == 2);
  const std::uint32_t size = get(program, once + 8);
  // De novo: lê a árvore que escreveu, troca o ícone e não o repete.
  REQUIRE(adam::putIcon(program, red()));
  CHECK(get(program, coff + 2, 2) == 3);
  CHECK(get(program, sections + 80 + 8) == size);
}

TEST_CASE("um programa do Linux volta como veio, e um .exe estragado não derruba") {
  std::string linux =
      "\x7F"
      "ELF";
  REQUIRE(adam::putIcon(linux, red()));
  CHECK(linux ==
        "\x7F"
        "ELF");
  for (const std::size_t size : {std::size_t{2}, std::size_t{0x40}, std::size_t{0x90}, sections + 20}) {
    std::string cut = smallProgram().substr(0, size);
    CHECK_FALSE(adam::putIcon(cut, red()));
  }
  std::string wrong = smallProgram();
  set(wrong, optional + 128, 0x7FFFFFFF);
  CHECK_FALSE(adam::putIcon(wrong, red()));
}
