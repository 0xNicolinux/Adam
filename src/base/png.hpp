#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"

namespace adam {

constexpr std::uint32_t maxImageSide = 16384;

[[nodiscard]] Result<Image> readPng(std::span<const std::byte> file);
[[nodiscard]] Result<std::vector<std::byte>> writePng(const Image& image);

}  // namespace adam
