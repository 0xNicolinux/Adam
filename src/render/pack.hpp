#pragma once
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "base/image.hpp"
#include "gpu/gpu.hpp"
#include "render/shrink.hpp"

namespace adam {

// Comprime uma imagem grande no formato que a placa lê direto: um byte por ponto, em vez de quatro. Vazio
// para quem fica como está: as pequenas, e o pixel art, em que qualquer erro apareceria.
[[nodiscard]] std::optional<PackedImage> pack(const std::vector<Image>& levels, Meaning meaning);

// Para guardar em um arquivo. O que não foi gravado por written, ou está pela metade, volta vazio.
[[nodiscard]] std::string written(const PackedImage& image);
[[nodiscard]] std::optional<PackedImage> readPacked(const std::string& bytes);

// Se nenhum ponto abre um furo na superfície. Na dúvida, falso.
[[nodiscard]] bool isWhole(const Image& image);
[[nodiscard]] bool isWhole(const PackedImage& image);

}  // namespace adam
