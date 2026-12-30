#pragma once
#include <cstdint>
#include <unordered_map>

#include "base/error.hpp"
#include "render/assets.hpp"
#include "render/customs.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

// Os objetos de um quadro, pelo lugar deles na lista de entidades.
using KnownLooks = std::unordered_map<std::uint32_t, Look>;

// Junta os objetos por modelo e completa instances, batches, balls e bones de input.
// before é onde cada um estava no quadro anterior, para o antisserrilhado saber quanto andou; carried, quanto
// a câmera andou desde ele.
struct PastLooks {
  const KnownLooks* looks = nullptr;
  Vec3 carried = {};
};
Result<void> addLooks(const Scene& scene, PastLooks before, Assets& assets, Customs& customs,
                      FrameInput& input);

}  // namespace adam
