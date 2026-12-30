#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"

struct SDL_Window;

namespace adam {

// Uma janela do sistema, pronta para o Vulkan. Só existe uma por vez.
class Window {
 public:
  static Result<Window> open(const std::string& title, Extent size);

  // Lê o que aconteceu desde a última vez e atualiza Buttons. Falso quando a pessoa pediu para fechar.
  // escapeCloses: Escape é um desses pedidos; um jogo que usa a tecla não quer isso.
  [[nodiscard]] static bool poll(bool escapeCloses);
  void fullscreen(bool wanted);
  // Falso na janela sem tela do SDL, a dos testes.
  [[nodiscard]] static bool seen();
  void icon(Image image);
  void name(const std::string& title);
  // Mostra um erro em uma caixinha, com ou sem janela aberta.
  static void complain(const std::string& text);
  // Alguém está escrevendo: as teclas viram texto, e um aparelho sem teclado mostra o dele.
  void write(bool wanted);
  // Esconde o ponteiro e o prende na janela, para olhar em volta.
  void holdPointer(bool wanted);
  // A pasta em que este jogo guarda dados neste computador. Vazia se o sistema não tem uma.
  [[nodiscard]] static std::string playerFolder(const std::string& game);
  // As línguas que a pessoa escolheu no sistema, como "pt-BR", da preferida para a menos.
  [[nodiscard]] static std::vector<std::string> languages();
  // Em pixels de verdade, já com a escala da tela. Zero quando está minimizada.
  [[nodiscard]] Extent pixels() const;
  // Quantos pixels há em um ponto da janela, a medida do ponteiro do mouse.
  [[nodiscard]] float density() const;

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
  bool fullscreen_ = false, writing_ = false, holding_ = false;
};

}  // namespace adam
