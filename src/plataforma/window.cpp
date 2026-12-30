#include "plataforma/window.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_vulkan.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "plataforma/buttons.hpp"

namespace adam {
namespace {

std::unexpected<Error> failed(std::string_view what) {
  return std::unexpected(Error{std::format("{}: {}", what, SDL_GetError())});
}

}  // namespace

void Window::Close::operator()(SDL_Window* window) const {
  Buttons::close();
  SDL_DestroyWindow(window);
  SDL_Quit();
}

Result<Window> Window::open(const std::string& title, Extent size) {
  if (!SDL_Init(SDL_INIT_VIDEO)) return failed("não consegui usar a tela");
  // Sem isto o jogo só fica sem controle: não é motivo para não abrir.
  SDL_InitSubSystem(SDL_INIT_GAMEPAD);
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

bool Window::poll(bool escapeCloses) {
  bool open = true;
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (event.type == SDL_EVENT_QUIT) open = false;
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && escapeCloses) open = false;
    Buttons::handle(event);
  }
  Buttons::settle();
  return open;
}

void Window::fullscreen(bool wanted) {
  if (wanted == std::exchange(fullscreen_, wanted)) return;
  SDL_SetWindowFullscreen(window_.get(), wanted);
}

bool Window::seen() {
  const char* const driver = SDL_GetCurrentVideoDriver();
  return driver == nullptr || std::string_view(driver) != "offscreen";
}

void Window::icon(Image image) {
  const auto width = static_cast<int>(image.extent.width);
  SDL_Surface* const surface = SDL_CreateSurfaceFrom(width, static_cast<int>(image.extent.height),
                                                     SDL_PIXELFORMAT_RGBA32, image.rgba.data(), width * 4);
  if (surface == nullptr) return;
  SDL_SetWindowIcon(window_.get(), surface);
  SDL_DestroySurface(surface);
}

void Window::name(const std::string& title) { SDL_SetWindowTitle(window_.get(), title.c_str()); }

void Window::complain(const std::string& text) {
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "O jogo parou", text.c_str(), nullptr);
}

void Window::write(bool wanted) {
  if (wanted == std::exchange(writing_, wanted)) return;
  Buttons::write(wanted);
  if (wanted) {
    SDL_StartTextInput(window_.get());
  } else {
    SDL_StopTextInput(window_.get());
  }
}

void Window::holdPointer(bool wanted) {
  if (wanted == std::exchange(holding_, wanted)) return;
  SDL_SetWindowRelativeMouseMode(window_.get(), wanted);
}

std::string Window::playerFolder(const std::string& game) {
  char* const path = SDL_GetPrefPath(nullptr, game.c_str());
  std::string out = path != nullptr ? path : "";
  SDL_free(path);
  return out;
}

float Window::density() const { return SDL_GetWindowPixelDensity(window_.get()); }

std::vector<std::string> Window::languages() {
  int count = 0;
  SDL_Locale** const found = SDL_GetPreferredLocales(&count);
  std::vector<std::string> out;
  for (const SDL_Locale* locale : std::span(found, static_cast<std::size_t>(count))) {
    const std::string language = locale->language;
    out.push_back(locale->country != nullptr ? language + "-" + locale->country : language);
  }
  SDL_free(static_cast<void*>(found));
  return out;
}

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
