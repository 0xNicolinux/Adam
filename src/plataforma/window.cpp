#include "plataforma/window.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_vulkan.h>

#include <array>
#include <bit>
#include <cstdint>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "base/image.hpp"

namespace adam {
namespace {

std::unexpected<Error> failed(std::string_view what) {
  return std::unexpected(Error{std::format("{}: {}", what, SDL_GetError())});
}

// As teclas apertadas desde o último passo. Só existe uma janela, e o SDL também guarda o teclado assim.
std::array<bool, SDL_SCANCODE_COUNT> taps{};

}  // namespace

void Window::Close::operator()(SDL_Window* window) const {
  SDL_DestroyWindow(window);
  SDL_Quit();
}

Result<Window> Window::open(const std::string& title, Extent size) {
  if (!SDL_Init(SDL_INIT_VIDEO)) return failed("não consegui usar a tela");
  Window window;
  constexpr SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  window.window_.reset(
      SDL_CreateWindow(title.c_str(), static_cast<int>(size.width), static_cast<int>(size.height), flags));
  if (!window.window_) {
    auto error = failed("não consegui abrir a janela");
    SDL_Quit();
    return error;
  }
  return window;
}

bool Window::poll() {
  bool open = true;
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (event.type == SDL_EVENT_QUIT) open = false;
    if (event.type == SDL_EVENT_KEY_DOWN) taps.at(event.key.scancode) = true;
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) open = false;
  }
  return open;
}

bool Window::isKey(const std::string& key) {
  return SDL_GetScancodeFromName(key.c_str()) != SDL_SCANCODE_UNKNOWN;
}

bool Window::held(const std::string& key) {
  const SDL_Scancode code = SDL_GetScancodeFromName(key.c_str());
  return taps.at(code) || SDL_GetKeyboardState(nullptr)[code];
}

void Window::forgetTaps() { taps.fill(false); }

Extent Window::pixels() const {
  int width = 0;
  int height = 0;
  SDL_GetWindowSizeInPixels(window_.get(), &width, &height);
  if ((SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_MINIMIZED) != 0) return {};
  return {.width = static_cast<std::uint32_t>(width), .height = static_cast<std::uint32_t>(height)};
}

std::span<const char* const> Window::vulkanExtensions() {
  std::uint32_t count = 0;
  const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
  return {names, count};
}

Window::Function Window::vulkanLoader() { return SDL_Vulkan_GetVkGetInstanceProcAddr(); }

Result<std::uint64_t> Window::vulkanSurface(void* instance) const {
  VkSurfaceKHR surface{};
  if (!SDL_Vulkan_CreateSurface(window_.get(), static_cast<VkInstance>(instance), nullptr, &surface)) {
    return failed("não consegui ligar a janela ao Vulkan");
  }
  return std::bit_cast<std::uint64_t>(surface);
}

}  // namespace adam
