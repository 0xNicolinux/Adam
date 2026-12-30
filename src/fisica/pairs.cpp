#include "fisica/pairs.hpp"

#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fisica/shapes.hpp"

namespace adam {

std::optional<std::uint64_t> PairRules::bitsOf(std::string_view names) {
  std::uint64_t bits = 0;
  while (!names.empty()) {
    const std::size_t end = std::min(names.find(' '), names.size());
    const std::string_view name = names.substr(0, end);
    names.remove_prefix(std::min(end + 1, names.size()));
    if (name.empty()) continue;
    const auto known = names_.find(name);
    if (known != names_.end()) {
      bits |= known->second;
      continue;
    }
    if (names_.size() == 64) return std::nullopt;
    bits |= names_.emplace(std::string(name), std::uint64_t{1} << names_.size()).first->second;
  }
  return bits;
}

void PairRules::put(std::uint32_t slot, const Traits& traits) {
  if (traits_.size() <= slot) traits_.resize(slot + std::size_t{1});
  traits_[slot] = traits;
}

void PairRules::assignJoints(std::vector<std::uint64_t> pairs) {
  joints_ = std::move(pairs);
  std::ranges::sort(joints_);
}

std::uint64_t PairRules::pair(std::uint32_t a, std::uint32_t b) {
  return (static_cast<std::uint64_t>(std::min(a, b)) << 32U) | std::max(a, b);
}

bool PairRules::meet(std::uint32_t a, std::uint32_t b) const {
  const Traits& first = traits_[a];
  const Traits& second = traits_[b];
  if ((first.groups & second.ignores) != 0 || (second.groups & first.ignores) != 0) return false;
  if (first.clan != 0 && first.clan == second.clan) return false;
  return joints_.empty() || !std::ranges::binary_search(joints_, pair(a, b));
}

bool landsOn(const JPH::Body& ledge, const Comer& comer, JPH::Vec3Arg touch) {
  const JPH::Vec3 up = ledge.GetRotation().RotateAxisY();
  const float rise = (comer.speed - ledge.GetPointVelocity(comer.at)).Dot(up);
  if (rise > 0.1F && !comer.held) return false;
  const float top =
      ledge.GetShape()->GetType() == JPH::EShapeType::Convex
          ? JPH::Vec3(ledge.GetPosition()).Dot(up) + reachOf(*ledge.GetShape(), ledge.GetRotation(), up)
          : touch.Dot(up);
  const float foot = JPH::Vec3(comer.at).Dot(up) - reachOf(comer.shape, comer.turn, -up);
  // Quem cai depressa já entrou um pouco antes de a simulação notar. No passo seguinte ele está parado, e
  // ainda dentro.
  const float sunk = comer.held ? comer.shape.GetInnerRadius() / 2 : 0;
  return foot >= top - 0.05F - sunk + std::min(rise / 60, 0.0F);
}

}  // namespace adam
