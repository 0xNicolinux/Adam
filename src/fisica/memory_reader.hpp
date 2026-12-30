#pragma once
#include <cstddef>
#include <span>

#include "fisica/jolt_world.hpp"

namespace adam {

// O que a memória da física precisa ter para servir a este mundo, já com os corpos postos.
struct MemoryNeeds {
  const JPH::PhysicsSystem& system;
  std::span<const std::size_t> joints;  // quantos bytes cada junta guarda, em ordem
  std::size_t walkers;
};

// O Jolt confia no que lê: um número de corpo ou uma contagem falsa estragaria a memória do programa. Isto
// percorre os bytes antes dele, no mesmo formato, e só aprova o que ele pode ler.
[[nodiscard]] bool isSoundMemory(std::span<const std::byte> bytes, const MemoryNeeds& needs);

}  // namespace adam
