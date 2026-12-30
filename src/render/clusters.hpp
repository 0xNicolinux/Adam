#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "render/frame_data.hpp"
#include "render/matrix.hpp"

namespace adam {

// Divide a vista em pedaços e diz, com um bit para cada esfera, quais tocam cada um. Pode marcar a mais,
// nunca a menos. deep: a câmera tem perspectiva.
[[nodiscard]] std::vector<std::uint32_t> clustersOf(const Matrix& clip, bool deep,
                                                    std::span<const Ball> balls);

}  // namespace adam
