#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "app/mentions.hpp"
#include "base/error.hpp"
#include "base/hdr.hpp"
#include "base/image.hpp"
#include "base/workers.hpp"
#include "gpu/gpu.hpp"
#include "render/quality.hpp"
#include "render/scene.hpp"
#include "render/skylight.hpp"

namespace {

std::string header(int width, int height) {
  return "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " + std::to_string(height) + " +X " +
         std::to_string(width) + "\n";
}

adam::Result<adam::Light> read(const std::string& file) {
  return adam::readHdr(std::as_bytes(std::span(file)));
}

// O número de 16 bits das imagens hdr, de volta a um comum.
float whole(std::uint16_t half) {
  const int power = (half / 1024) % 32;
  const float rest = static_cast<float>(half % 1024) / 1024;
  return power == 0 ? std::ldexp(rest, -14) : std::ldexp(1 + rest, power - 15);
}

}  // namespace

TEST_CASE("uma imagem .hdr traz a luz sem teto, com e sem compressão") {
  // 128 com expoente 130 vale 0.5 * 4.
  const auto plain = read(header(2, 1) + std::string("\x80\x40\x00\x82\x00\x00\x00\x00", 8));
  REQUIRE(plain);
  CHECK(plain->extent == adam::Extent{.width = 2, .height = 1});
  CHECK(plain->rgb[0] == doctest::Approx(2).epsilon(0.01));
  CHECK(plain->rgb[1] == doctest::Approx(1).epsilon(0.02));
  CHECK(plain->rgb[5] == 0);
  // Oito pontos iguais, um canal de cada vez.
  std::string row("\x02\x02\x00\x08", 4);
  for (const char value : {'\x80', '\x80', '\x80', '\x81'}) row += std::string{'\x88', value};
  const auto packed = read(header(8, 1) + row);
  REQUIRE(packed);
  CHECK(packed->rgb.back() == doctest::Approx(1).epsilon(0.01));
}

TEST_CASE("um .hdr cortado ou de outro tipo é um erro, e não uma imagem errada") {
  CHECK_FALSE(read("PNG"));
  CHECK_FALSE(read(header(8, 4) + "\x02\x02"));
}

TEST_CASE("um céu de uma cor só ilumina igual para todo lado, em toda aspereza") {
  adam::Light sky{.extent = {.width = 64, .height = 32},
                  .rgb = std::vector<float>(std::size_t{64} * 32 * 3, 0.5F)};
  const adam::PackedImage levels = adam::skyLevels(sky);
  CHECK(levels.extent == adam::Extent{.width = 512, .height = 256});
  // De cada ponto, vermelho, verde, azul e opacidade em 16 bits.
  float least = 9, most = 0;
  for (std::size_t i = 0; i + 8 <= levels.bytes.size(); i += 8) {
    std::array<std::uint16_t, 4> cell{};
    std::memcpy(cell.data(), &levels.bytes[i], sizeof cell);
    least = std::min(least, whole(cell[0]));
    most = std::max(most, whole(cell[0]));
  }
  CHECK(least == doctest::Approx(0.5).epsilon(0.02));
  CHECK(most == doctest::Approx(0.5).epsilon(0.02));
}

TEST_CASE("os arquivos citados com * são os que existem na pasta") {
  const auto read = [](const std::string&) -> adam::Result<std::string> { return ""; };
  const auto list = [](const std::string& pattern) {
    if (pattern == "ceu*.hdr") return std::vector<std::string>{"ceu0.hdr"};
    return std::vector<std::string>{"objetos/a.glb", "objetos/b.glb"};
  };
  const adam::Mentions found = adam::mentionsOf(R"(return {"objetos/*.glb", "ceu*.hdr"})", read, list);
  CHECK(found.needs.models == std::vector<std::string>{"objetos/a.glb", "objetos/b.glb"});
  CHECK(found.needs.arounds == std::vector<std::string>{"ceu0.hdr"});
}

TEST_CASE("o que é urgente passa na frente do que só adianta") {
  std::mutex mutex;
  std::condition_variable news;
  bool open = false;
  std::size_t done = 0;
  std::vector<int> order;
  {
    adam::Workers workers(1);
    workers.add([&] {
      std::unique_lock lock(mutex);
      news.wait(lock, [&] { return open; });
    });
    for (const auto& [name, urgent] : {std::pair{1, false}, std::pair{2, true}, std::pair{3, false}}) {
      workers.add(
          [&, name] {
            const std::scoped_lock lock(mutex);
            order.push_back(name);
            ++done;
            news.notify_all();
          },
          urgent);
    }
    std::unique_lock lock(mutex);
    open = true;
    news.notify_all();
    news.wait(lock, [&] { return done == 3; });
  }
  CHECK(order == std::vector<int>{2, 1, 3});
}

TEST_CASE("cada predefinição gráfica pede pelo menos o que a anterior pede") {
  using adam::Preset;
  adam::Quality before = adam::qualityOf(Preset::minimum);
  for (const Preset preset : {Preset::low, Preset::medium, Preset::high, Preset::ultra}) {
    const adam::Quality now = adam::qualityOf(preset);
    CHECK(now.scale >= before.scale);
    CHECK(now.shadowSide >= before.shadowSide);
    CHECK(now.cloudSteps >= before.cloudSteps);
    CHECK(now.rays >= before.rays);
    CHECK(now.bounce >= before.bounce);
    before = now;
  }
  adam::Scene scene;
  scene.grade.bloom = 1;
  scene.lens.motion = 0.5F;
  scene.shade.bounce = 1;
  adam::ease(adam::qualityOf(Preset::high), scene);
  CHECK(scene.lens.motion == 0.5F);
  adam::ease(adam::qualityOf(Preset::minimum), scene);
  CHECK(scene.grade.bloom == 0);
  CHECK(scene.lens.motion == 0);
  CHECK(scene.shade.bounce == 0);
}
