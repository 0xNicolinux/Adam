#include "image.hpp"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 8192
#include "third_party/stb/stb_image.h"
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace adam {
SurfacePtr decodeImage(const unsigned char *bytes, size_t size) {
  int w = 0, h = 0, n = 0;
  unsigned char *pixels =
      size && size < (1u << 30)
          ? stbi_load_from_memory(bytes, int(size), &w, &h, &n, 4)
          : nullptr;
  SurfacePtr out(nullptr, SDL_DestroySurface);
  if (!pixels)
    return out;
  SurfacePtr view(
      SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4),
      SDL_DestroySurface);
  if (view)
    out.reset(SDL_DuplicateSurface(view.get()));
  view.reset();
  stbi_image_free(pixels);
  return out;
}
SurfacePtr loadImage(const std::filesystem::path &file) {
  std::ifstream in(file, std::ios::binary);
  std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(in), {});
  return decodeImage(bytes.data(), bytes.size());
}
bool imageName(const std::string &file) {
  return file.ends_with(".png") || file.ends_with(".jpg") ||
         file.ends_with(".jpeg");
}
} // namespace adam
