#include "fisica/wakes.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>

#include "base/math.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

constexpr std::size_t mostRings = 64;  // cada um custa uma conta por ponto de água na tela
constexpr double least = 0.002;        // metros: mais baixo que isto, ninguém vê
constexpr double pause = 0.25;         // segundos entre dois anéis do mesmo corpo

double secondsOf(const World& world) { return std::fmod(static_cast<double>(world.frame()) / 60, 3600); }

}  // namespace

Wakes::Wakes(const Schema& schema) {
  const auto component = schema.component("waterRing");
  const auto field = [&](std::string_view name) {
    const auto found = schema.field(name);
    if (!found) throw std::logic_error("faltam os componentes dos anéis da água");
    return *found;
  };
  if (!component) throw std::logic_error("faltam os componentes dos anéis da água");
  mask_ = schema.withNeeds(*component);
  at_ = field("at");
  from_ = field("ringFrom");
  height_ = field("ringHeight");
  by_ = field("ringBy");
  waves_ = field("buoyWaves");
  last_ = field("buoyRing");
}

void Wakes::settle(World& world) {
  alive_ = 0;
  world.each(mask_, found_);
  const double now = secondsOf(world);
  for (const EntityId id : found_) {
    if (world.read<EntityId>(id, by_) == EntityId{}) continue;
    const double age = now - world.read<double>(id, from_);
    const double left = world.read<double>(id, height_) * exp(-1.1 * age);  // como em estado/pool.cpp
    if (age >= 0 && age <= 5 && left > least) {
      ++alive_;
    } else {
      world.destroy(id);
    }
  }
}

void Wakes::stir(World& world, const Stir& stir) {
  const double force = world.read<double>(stir.by, waves_);
  if (!(force > 0) || alive_ >= mostRings) return;
  const double now = secondsOf(world);
  const double since = now - world.read<double>(stir.by, last_);
  if (since >= 0 && since < pause) return;
  const double speed =
      std::max(std::abs(stir.rise) - 0.15F, 0.0F) + (0.4F * std::max(stir.slide - 0.4F, 0.0F));
  const double height = std::min(0.035 * speed * std::min(stir.wide, 3.0F) * force, 0.16);
  if (!(height > 2 * least)) return;
  const auto ring = world.spawn();
  if (!ring) return;  // a partida está cheia: a água fica lisa
  for (std::uint32_t i = 0; i < world.schema().components().size(); ++i) {
    if ((mask_ >> i & 1U) != 0) world.add(*ring, i);
  }
  world.write(*ring, at_, stir.at);
  world.write(*ring, from_, now);
  world.write(*ring, height_, height);
  world.write(*ring, by_, stir.by);
  world.write(stir.by, last_, now);
  ++alive_;
}

}  // namespace adam
