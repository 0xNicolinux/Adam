#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "base/image.hpp"

namespace adam {

// O que a interface quer por cima da cena: uma lista de ordens, sem saber da placa. As medidas são em pontos
// da tela, com y para baixo, e as cores já vêm na curva da tela e multiplicadas pelo alfa.

// Igual a Corner em shaders/overlay.slang.
struct OverlayVertex {
  std::array<float, 2> at{};
  std::array<std::uint8_t, 4> color{};
  std::array<float, 2> uv{};
};
struct OverlayMesh {
  std::vector<OverlayVertex> vertices;
  std::vector<std::uint32_t> indices;
};

// Uma imagem que veio de Renderer::keep(), ou uma guardada por OverlaySave. O zero é nenhuma.
struct OverlayImage {
  std::uint32_t number = 0;
  bool saved = false;
};

struct OverlayBox {
  std::int32_t left = 0, top = 0, right = 0, bottom = 0;
};

// Igual a Gradient em shaders/overlay.slang.
struct OverlayGradient {
  static constexpr std::size_t maxStops = 16;
  enum class Kind : std::uint32_t { linear, radial, conic };
  struct Stop {
    std::array<float, 4> color{};
    float place = 0;
    std::array<float, 3> unused{};
  };
  Kind kind = Kind::linear;
  std::uint32_t count = 0, repeats = 0, unused = 0;
  std::array<float, 2> from{}, along{};
  std::array<Stop, maxStops> stops{};
};

// Onde e como uma malha é desenhada.
struct OverlayPlace {
  std::shared_ptr<const OverlayMesh> mesh;
  std::array<float, 2> shift{};
  std::array<std::array<float, 4>, 4> turn{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::optional<OverlayBox> inside;  // só pinta aqui dentro
};

struct OverlayDraw {
  OverlayPlace place;
  OverlayImage image;
  std::shared_ptr<const OverlayGradient> gradient;
  bool masked = false;  // só dentro do último recorte
};
// Muda o recorte: só a malha, só fora dela, ou o que já havia dentro dela.
struct OverlayMask {
  enum class Kind : std::uint8_t { inside, outside, both };
  OverlayPlace place;
  Kind kind = Kind::inside;
};
// Uma camada nova, vazia, recebe o que vier a seguir, até sair.
struct OverlayPush {};
struct OverlayPop {};

struct OverlayFilter {
  enum class Kind : std::uint8_t { colors, blur, shadow, mask };
  Kind kind = Kind::colors;
  // colors: cada linha faz um canal a partir de vermelho, verde, azul e alfa.
  std::array<std::array<float, 4>, 4> matrix{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  float blur = 0;                // blur e shadow: o desvio padrão, em pontos
  std::array<float, 2> shift{};  // shadow
  std::array<float, 4> color{};  // shadow
  std::uint32_t saved = 0;       // mask: a imagem guardada
};
// Leva uma camada a outra, pelos filtros. As camadas são contadas de 0, que já tem a cena.
struct OverlayCompose {
  std::uint32_t from = 0, to = 0;
  bool replace = false, masked = false;
  std::vector<OverlayFilter> filters;
  std::optional<OverlayBox> inside;
};
// Guarda um pedaço da camada de cima em uma imagem, ou a camada toda, reduzida ao tamanho dela.
struct OverlaySave {
  std::uint32_t number = 0;
  OverlayBox from;
  bool whole = false;
  std::function<void(Image)> taken = {};  // se houver, também a recebe, um ou dois quadros depois
};

struct Overlay {
  using Order = std::variant<OverlayDraw, OverlayMask, OverlayPush, OverlayPop, OverlayCompose, OverlaySave>;
  // Uma imagem guardada dura de um quadro para o outro enquanto estiver aqui.
  struct Saved {
    std::uint32_t number = 0;
    Extent extent;
  };
  std::vector<Order> orders;
  std::vector<Saved> saved;
};

}  // namespace adam
