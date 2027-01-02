#pragma once
// Só para dentro do módulo gpu: nenhum cabeçalho que os outros módulos usam inclui este.
#include <vulkan/vulkan_core.h>

#include <stdexcept>
#include <string>

namespace adam {

// Dentro do módulo, falha do Vulkan é exceção; a classe Gpu a transforma em Error.
struct VulkanError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// A placa caiu ou foi reiniciada: nada mais do que está nela serve.
struct LostError : VulkanError {
  using VulkanError::VulkanError;
};

// Junta opções do Vulkan. Os nomes delas são enums com sinal, que o | direto não aceita bem.
template <class... Bits>
constexpr VkFlags flags(Bits... bits) {
  return (static_cast<VkFlags>(bits) | ...);
}

inline void check(VkResult result, const char* what) {
  if (result == VK_ERROR_DEVICE_LOST) throw LostError(what);
  if (result != VK_SUCCESS) {
    throw VulkanError(std::string(what) + " (Vulkan " + std::to_string(static_cast<int>(result)) + ")");
  }
}

}  // namespace adam
