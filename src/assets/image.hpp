#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <memory>

namespace adam {
using SurfacePtr = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
// Decodifica PNG ou JPG para RGBA32. Devolve vazio quando não consegue.
SurfacePtr loadImage(const std::filesystem::path &file);
SurfacePtr decodeImage(const unsigned char *bytes, size_t size);
// Extensões aceitas para imagens de um projeto.
bool imageName(const std::string &file);
} // namespace adam
