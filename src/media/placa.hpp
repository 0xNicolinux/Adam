#pragma once
#include <SDL3/SDL.h>
#include <map>
#include <memory>
#include <string>
#include <tuple>

namespace adam {
// O que o 2D pede à placa além do que o SDL_Renderer faz: imagens com cópias reduzidas, alvos de mais
// precisão e os shaders de src/media/tela.
class Board {
public:
  // Solta a textura da SDL e, se a imagem é nossa, a da placa logo depois.
  struct Free {
    SDL_GPUDevice *device = nullptr;
    SDL_GPUTexture *own = nullptr;
    void operator()(SDL_Texture *t) const {
      SDL_DestroyTexture(t);
      if (own)
        SDL_ReleaseGPUTexture(device, own);
    }
  };
  using Texture = std::unique_ptr<SDL_Texture, Free>;
  explicit Board(SDL_Renderer *renderer);
  ~Board();
  Board(const Board &) = delete;
  Board &operator=(const Board &) = delete;

  // Pixels RGBA de 8 bits por canal, ou de 16 com deep; mips cria as cópias reduzidas.
  Texture image(const void *pixels, int w, int h, bool mips, bool deep = false) const;
  // thin: 8 bits. page: 10 bits, sem transparência útil. light: aceita valores acima de 1.
  enum class Kind { thin, page, light };
  Texture target(int w, int h, Kind kind) const;

  void use(const char *shader) const; // vale para o que for desenhado até off()
  void blur(float dx, float dy, float sigma) const;
  void reduce(const SDL_FRect &source) const;
  void off() const { SDL_SetGPURenderState(r, nullptr); }

private:
  SDL_Renderer *r;
  SDL_GPUDevice *device;
  std::map<std::string, SDL_GPUShader *> shaders;
  std::map<std::string, SDL_GPURenderState *> states;
  mutable std::map<std::tuple<float, float, float, float>, SDL_GPURenderState *> cuts; // um por recorte de folha
  SDL_GPURenderState *make(const char *shader) const;
};
} // namespace adam
