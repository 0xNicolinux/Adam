#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace adam {

enum class Format : std::uint8_t {
  color,   // 8 bits por canal, já na curva da tela
  hdr,     // luz de verdade, sem teto, em 16 bits
  motion,  // dois números com sinal: quanto cada ponto andou na tela, ou para onde ele aponta
  pair,    // dois números de 0 a 1
  depth,
  // Só para imagens prontas, em blocos comprimidos de 4 por 4 pontos.
  packedColor,   // vermelho, verde, azul e opacidade
  packedRelief,  // vermelho e verde
  packedFinish   // verde e azul
};

struct Rect {
  std::uint32_t x = 0, y = 0, width = 0, height = 0;
};

// O número é o lugar na lista de texturas que todo shader enxerga. O 0 é um ponto branco.
struct TextureId {
  std::uint32_t index = 0;
  bool whole = false;  // nenhum ponto dela deixa ver através
};
struct BufferId {
  std::uint32_t index = 0;
};
struct PipelineId {
  std::uint32_t index = 0;
};
// A forma de uma malha, para os raios.
struct SolidId {
  std::uint32_t index = 0;
};

// De onde sai a forma: posições em três floats no começo de cada vértice e três índices de 32 bits por
// triângulo.
struct SolidSpec {
  BufferId vertices, indices;
  std::uint32_t stride = 0;            // bytes de um vértice ao seguinte
  std::uint32_t corners = 0;           // quantos vértices
  std::uint32_t first = 0, count = 0;  // dos índices
};

// Quanto uma passada ocupou a placa, na média dos quadros medidos.
struct PassTime {
  std::string name;
  double milliseconds = 0;
  double recent = 0;  // a média dos últimos quadros
  double latest = 0;  // do último quadro que terminou
};

// Um jeito de desenhar triângulos. Mais perto = profundidade maior.
struct PipelineSpec {
  std::span<const std::uint32_t> code;  // SPIR-V
  const char* vertex;
  const char* fragment;  // nulo: só a profundidade, sem calcular nada por ponto
  std::vector<Format> colors;
  std::optional<Format> depth;
  // Mistura com o que já está lá, na proporção do alfa, e não esconde o que vier depois.
  bool blend = false;
  // Só pinta onde a profundidade já é a dele: outra passada decidiu quem está na frente.
  bool match = false;
  // Pinta em uma imagem de Graph::fine().
  bool fine = false;
};

}  // namespace adam
