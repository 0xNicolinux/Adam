#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "gpu/types.hpp"

namespace adam {

class Commands;

// Uma imagem do quadro.
struct GraphTexture {
  std::uint32_t index = 0;
};

struct Target {
  GraphTexture texture;
  std::optional<std::array<float, 4>> clear;  // vazio: continua o que já estava lá
};

// Uma passada diz o que lê e onde escreve; o que esperar e quando sai disso.
struct Pass {
  std::string name;
  std::vector<Target> colors;
  std::optional<Target> depth;
  std::vector<GraphTexture> reads;
  std::function<void(Commands&)> draw;
};

struct GraphImage {
  std::string name;
  Extent extent;
  Format format;
  bool kept = false;  // o conteúdo do quadro passado continua lá
};

// O plano de um quadro: as imagens e as passadas, na ordem em que rodam.
class Graph {
 public:
  GraphTexture texture(std::string name, Extent extent, Format format) {
    images_.push_back({std::move(name), extent, format});
    return {static_cast<std::uint32_t>(images_.size() - 1)};
  }
  // Atravessa os quadros enquanto todos a pedirem com o mesmo nome e tamanho. Nova, vem com lixo.
  GraphTexture kept(std::string name, Extent extent, Format format) {
    const GraphTexture made = texture(std::move(name), extent, format);
    images_.back().kept = true;
    return made;
  }
  void pass(Pass pass) { passes_.push_back(std::move(pass)); }

  [[nodiscard]] const std::vector<GraphImage>& images() const { return images_; }
  [[nodiscard]] const std::vector<Pass>& passes() const { return passes_; }

 private:
  std::vector<GraphImage> images_;
  std::vector<Pass> passes_;
};

}  // namespace adam
