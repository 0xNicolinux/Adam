#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include "base/error.hpp"
#include "base/image.hpp"

struct SDL_Window;

namespace adam {

// Uma janela do sistema, pronta para o Vulkan. Só existe uma por vez.
class Window {
 public:
  static Result<Window> open(const std::string& title, Extent size);

  // Lê o que aconteceu desde a última vez. Falso quando a pessoa pediu para fechar.
  [[nodiscard]] static bool poll();
  // As teclas têm os nomes do SDL: "A", "Left", "Space". São os lugares do teclado americano.
  [[nodiscard]] static bool isKey(const std::string& key);
  // Apertada agora ou em algum momento desde forgetTaps().
  [[nodiscard]] static bool held(const std::string& key);
  static void forgetTaps();
  // Em pixels de verdade, já com a escala da tela. Zero quando está minimizada.
  [[nodiscard]] Extent pixels() const;

  // O que o módulo gpu precisa, sem que este conheça o Vulkan.
  [[nodiscard]] static std::span<const char* const> vulkanExtensions();
  using Function = void (*)();
  [[nodiscard]] static Function vulkanLoader();
  // Cria a superfície na instância dada e devolve o número dela.
  [[nodiscard]] Result<std::uint64_t> vulkanSurface(void* instance) const;

 private:
  struct Close {
    void operator()(SDL_Window* window) const;
  };
  std::unique_ptr<SDL_Window, Close> window_;
};

}  // namespace adam
