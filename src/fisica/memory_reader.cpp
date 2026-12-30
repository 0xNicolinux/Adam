#include "fisica/memory_reader.hpp"

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyLockInterface.h>
#include <Jolt/Physics/Body/BodyPair.h>
#include <Jolt/Physics/Character/CharacterBase.h>
#include <Jolt/Physics/Character/CharacterID.h>
#include <Jolt/Physics/Collision/Shape/SubShapeID.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>
#include <Jolt/Physics/StateRecorder.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <utility>

#include "estado/schema.hpp"

namespace adam {
namespace {

// Bem além do que uma partida alcança, e longe de virar infinito em uma conta.
constexpr float farthest = 1e7F;
constexpr float strongest = 1e12F;
constexpr std::uint32_t pointsPerContact = 4;  // o que cabe em um contato do Jolt

class Reader {
 public:
  Reader(std::span<const std::byte> bytes, const MemoryNeeds& needs)
      : rest_(bytes), needs_(needs), locks_(needs.system.GetBodyLockInterfaceNoLock()) {}

  // Na ordem de PhysicsSystem::SaveState.
  [[nodiscard]] bool all() {
    if (value<JPH::EStateRecorderState>() != JPH::EStateRecorderState::All) return false;
    if (!numbers(1, 1) || !numbers(3, farthest) || !bodies() || !contacts() || !quickContacts()) return false;
    if (value<std::uint32_t>() != 0) return false;  // as juntas vêm à parte
    return std::ranges::all_of(needs_.joints, [&](std::size_t size) { return joint(size); }) && walkers() &&
           rest_.empty();
  }

 private:
  template <class T>
  std::optional<T> value() {
    if (rest_.size() < sizeof(T)) return std::nullopt;
    T out;
    std::memcpy(&out, rest_.data(), sizeof(T));
    rest_ = rest_.subspan(sizeof(T));
    return out;
  }
  bool numbers(std::size_t count, float limit) {
    for (; count > 0; --count) {
      const auto number = value<float>();
      if (!number || !(std::abs(*number) <= limit)) return false;
    }
    return true;
  }
  bool flag() { return value<std::uint8_t>().value_or(2) <= 1; }
  bool flags(int count) {
    for (; count > 0; --count) {
      if (!flag()) return false;
    }
    return true;
  }
  bool skip(std::size_t size) {
    if (rest_.size() < size) return false;
    rest_ = rest_.subspan(size);
    return true;
  }
  // Uma direção, de três números, ou um giro, de quatro.
  bool unit(int parts) {
    float length = 0;
    for (; parts > 0; --parts) {
      const float part = value<float>().value_or(farthest);
      length += part * part;
    }
    return std::abs(length - 1) < 2e-6F;
  }

  bool bodies() {
    const auto count = value<std::uint32_t>();
    if (!count) return false;
    std::int64_t last = -1;
    for (std::uint32_t i = 0; i < *count; ++i) {
      const auto id = value<JPH::BodyID>();
      const JPH::Body* const body = id ? locks_.TryGetBody(*id) : nullptr;
      // Em ordem, cada corpo só aparece uma vez.
      if (!id || body == nullptr || std::int64_t{id->GetIndex()} <= last) return false;
      last = id->GetIndex();
      const auto awake = value<std::uint8_t>();
      if (!awake || *awake > (body->IsStatic() ? 0 : 1)) return false;
      if (!numbers(3, farthest) || !unit(4)) return false;
      // Velocidades, e quem dorme está parado; forças; e o que diz se ele pode dormir.
      if (!body->IsStatic() && (!numbers(6, *awake == 1 ? farthest : 0) || !numbers(6, strongest) ||
                                !numbers(13, strongest) || !flag())) {
        return false;
      }
    }
    return true;
  }

  // O Jolt grava em ordem e exige que nada se repita.
  template <class T>
  std::optional<T> next(std::optional<T>& last) {
    const auto now = value<T>();
    if (!now || (last && !(*last < *now))) return std::nullopt;
    last = now;
    return now;
  }

  bool contacts() {
    const auto pairs = value<std::uint32_t>();
    if (!pairs) return false;
    std::optional<JPH::BodyPair> lastPair;
    for (std::uint32_t i = 0; i < *pairs; ++i) {
      const auto pair = next(lastPair);
      if (!pair || !numbers(6, 2 * farthest)) return false;
      const auto touches = value<std::uint32_t>();
      if (!touches) return false;
      std::optional<JPH::SubShapeIDPair> lastTouch;
      for (std::uint32_t j = 0; j < *touches; ++j) {
        const auto touch = next(lastTouch);
        if (!touch || !(JPH::BodyPair(touch->GetBody1ID(), touch->GetBody2ID()) == *pair)) return false;
        const auto points = value<std::uint16_t>();
        if (!points || *points == 0 || *points > pointsPerContact) return false;
        if (!unit(3) || !numbers(3, strongest) || !numbers(std::size_t{7} * *points, strongest)) return false;
      }
    }
    return true;
  }
  // Os de quem anda rápido demais guardam só o nome do par.
  bool quickContacts() {
    const auto count = value<std::uint32_t>();
    if (!count) return false;
    std::optional<JPH::SubShapeIDPair> last;
    for (std::uint32_t i = 0; i < *count; ++i) {
      if (!next(last)) return false;
    }
    return true;
  }

  bool joint(std::size_t size) {
    return size > 0 && flag() && (size - 1) % sizeof(float) == 0 &&
           numbers((size - 1) / sizeof(float), strongest);
  }

  bool walkers() {
    for (std::size_t i = 0; i < needs_.walkers; ++i) {
      const auto ground = value<JPH::CharacterBase::EGroundState>();
      if (!ground ||
          std::to_underlying(*ground) > std::to_underlying(JPH::CharacterBase::EGroundState::InAir))
        return false;
      if (!skip(sizeof(JPH::BodyID) + sizeof(JPH::SubShapeID)) || !numbers(9, farthest)) return false;
      if (!numbers(3, farthest) || !unit(4) || !numbers(3, farthest) || !numbers(1, 1) || !flag())
        return false;
      const auto touches = value<std::uint32_t>();
      if (!touches) return false;
      for (std::uint32_t j = 0; j < *touches; ++j) {
        if (!skip(sizeof(JPH::BodyID) + sizeof(JPH::CharacterID) + sizeof(JPH::SubShapeID)) ||
            !numbers(14, farthest) || value<std::uint8_t>().value_or(3) > 2 || !flags(4)) {
          return false;
        }
      }
      const auto near = value<std::uint32_t>();
      if (!near || !skip(*near * sizeof(EntityId))) return false;
    }
    return true;
  }

  std::span<const std::byte> rest_;
  const MemoryNeeds& needs_;
  const JPH::BodyLockInterfaceNoLock& locks_;
};

}  // namespace

bool isSoundMemory(std::span<const std::byte> bytes, const MemoryNeeds& needs) {
  return Reader(bytes, needs).all();
}

}  // namespace adam
