// Estraga a parte da física em uma foto boa e joga a partir dela. Qualquer acesso errado à memória derruba o
// teste.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "base/hash.hpp"
#include "estado/photo_format.hpp"
#include "estado/world.hpp"
#include "jogo/game.hpp"

namespace {

constexpr const char* rules = R"(
local v = vector.create
return {
  start = function()
    spawn("body", { at = v(0, -0.5, 0), size = v(40, 1, 40), kind = "fixed" })
    local last = spawn("body", { at = v(0, 0.5, 0) })
    for i, link in { "hinge", "slide", "cone", "weld", "rope", "ball" } do
      local box = spawn("body", { at = v(i * 1.5, 0.5, 0), size = v(1, 1, 1) })
      spawn("body", { at = v(i * 1.5, 1.6, 0), shape = "sphere", size = v(1, 0, 0) })
      spawn("joint", { link = link, from = last, to = box, slack = 2 })
      last = box
    end
    spawn("walker", { at = v(-3, 1, 0), size = v(0.6, 1.8, 0), shape = "capsule" })
    spawn("body", { at = v(-3.5, 0.4, 0), size = v(0.5, 0.5, 0.5) })
  end,
  step = function() for _, one in each("walker") do one.speed = v(-1, one.speed.y, 0) end end,
}
)";

const adam::GameSource& source() {
  static const adam::GameSource made = {
      .components = "return {}", .rules = rules, .read = [](const std::string& name) {
        return adam::Result<std::string>(std::unexpected(adam::Error{"não existe", name}));
      }};
  return made;
}

std::vector<std::byte> goodPhoto() {
  auto game = adam::Game::start(source(), 1);
  if (!game) std::abort();
  for (int i = 0; i < 40; ++i) {
    if (!game->step({})) std::abort();
  }
  std::vector<std::byte> photo = game->photo();
  if (!adam::Game::open(source(), photo)) std::abort();
  return photo;
}

std::size_t whereMemory(std::span<const std::byte> photo) {
  auto game = adam::Game::start(source(), 1);
  std::vector<std::byte> memory;
  if (!game || !adam::World::open(game->world().schema(), photo, &memory) || memory.size() < 100)
    std::abort();
  return photo.size() - memory.size();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  static const std::vector<std::byte> good = goodPhoto();
  static const std::size_t start = whereMemory(good);
  std::vector<std::byte> photo = good;
  const std::span<const std::uint8_t> input(data, size);
  // Trincas: onde (2 bytes) e o novo valor.
  for (std::size_t i = 0; i + 2 < size; i += 3) {
    const std::size_t at = input[i] | static_cast<std::size_t>(input[i + 1]) << 8U;
    photo[start + at % (photo.size() - start)] = static_cast<std::byte>(input[i + 2]);
  }
  adam::PhotoHeader header;
  std::memcpy(&header, photo.data(), sizeof(header));
  header.body = adam::hashLong(std::span(photo).subspan(sizeof(header)));
  std::memcpy(photo.data(), &header, sizeof(header));
  auto game = adam::Game::open(source(), photo);
  for (int i = 0; game && i < 3; ++i) {
    if (!game->step({})) break;
  }
  return 0;
}
