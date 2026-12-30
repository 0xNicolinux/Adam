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

// Memória do quadro que os shaders também escrevem.
struct GraphBuffer {
  std::uint32_t index = 0;
};

struct Target {
  GraphTexture texture;
  std::optional<std::array<float, 4>> clear;  // vazio: continua o que já estava lá
  // De uma imagem com várias amostras por ponto: recebe a média delas no fim da passada.
  std::optional<GraphTexture> average = {};
};

// Um objeto na cena dos raios.
struct PlacedSolid {
  std::array<std::array<float, 4>, 3> rows{};  // do modelo para o mundo
  std::uint32_t number = 0;                    // o que o shader recebe dele, até 24 bits
  bool solid = true;                           // falso: o shader decide, ponto a ponto, se o raio para
  SolidId shape;
  std::optional<std::uint32_t> shaped = {};  // no lugar de shape: qual de Raise::shaped
};
// Uma malha que uma passada deste quadro escreveu.
struct ShapedSolid {
  GraphBuffer vertices;
  std::uint64_t start = 0;  // em bytes
  std::uint32_t stride = 0, corners = 0;
  BufferId indices;
  std::uint32_t first = 0, count = 0;
};
// A cena que os raios das passadas seguintes percorrem.
struct Raise {
  std::vector<ShapedSolid> shaped;
  std::vector<PlacedSolid> placed;
};

// Uma passada diz o que lê e onde escreve; o que esperar e quando sai disso.
struct Pass {
  std::string name;
  std::vector<Target> colors;
  std::optional<Target> depth;
  std::vector<GraphTexture> reads;
  std::vector<GraphBuffer> fills = {};     // zerados antes dela, que os preenche
  std::vector<GraphBuffer> consults = {};  // preenchidos por outra
  std::optional<Extent> area = {};         // o tamanho dela, se não pinta imagem nenhuma
  std::function<void(Commands&)> draw = {};
  std::optional<Raise> raise = {};  // em vez de desenhar, monta a cena dos raios
};

struct GraphImage {
  std::string name;
  Extent extent;
  Format format;
  bool kept = false;  // o conteúdo do quadro passado continua lá
  bool fine = false;  // quatro amostras por ponto, para bordas lisas; só outra imagem, com average, a lê
};

struct GraphMemory {
  std::string name;
  std::uint64_t size = 0;
};

// Traz uma imagem Format::color da placa. give a recebe um ou dois quadros depois, sem ninguém esperar.
struct Fetch {
  GraphTexture texture;
  std::function<void(Image)> give;
};

// O plano de um quadro: as imagens, a memória e as passadas, na ordem em que rodam.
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
  GraphTexture fine(std::string name, Extent extent, Format format) {
    const GraphTexture made = texture(std::move(name), extent, format);
    images_.back().fine = true;
    return made;
  }
  GraphBuffer buffer(std::string name, std::uint64_t size) {
    buffers_.push_back({std::move(name), size});
    return {static_cast<std::uint32_t>(buffers_.size() - 1)};
  }
  void pass(Pass pass) { passes_.push_back(std::move(pass)); }
  // Depois de todas as passadas.
  void fetch(Fetch fetch) { fetches_.push_back(std::move(fetch)); }
  // Um quadro que não refaz a cena: as imagens que ele não pede continuam lá, à espera da volta dela.
  void hold() { holding_ = true; }
  [[nodiscard]] bool holding() const { return holding_; }

  [[nodiscard]] const std::vector<GraphImage>& images() const { return images_; }
  [[nodiscard]] const std::vector<GraphMemory>& buffers() const { return buffers_; }
  [[nodiscard]] const std::vector<Pass>& passes() const { return passes_; }
  [[nodiscard]] const std::vector<Fetch>& fetches() const { return fetches_; }

 private:
  std::vector<GraphImage> images_;
  std::vector<GraphMemory> buffers_;
  std::vector<Pass> passes_;
  std::vector<Fetch> fetches_;
  bool holding_ = false;
};

}  // namespace adam
