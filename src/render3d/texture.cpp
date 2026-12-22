#include "texture.hpp"
#include "assets/image.hpp"
#include "gl.hpp"

namespace adam::three {
unsigned uploadTexture(int w, int h, const void *pixels, int filter) {
  GLuint t;
  glGenTextures(1, &t);
  glBindTexture(GL_TEXTURE_2D, t);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               pixels);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  return t;
}
unsigned surfaceTexture(SDL_Surface *raw, int filter) {
  auto *img = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32) : nullptr;
  SDL_DestroySurface(raw);
  if (!img)
    return 0;
  auto t = uploadTexture(img->w, img->h, img->pixels, filter);
  SDL_DestroySurface(img);
  return t;
}
unsigned TextureCache::get(const models::Part &p) {
  if (p.png.empty())
    return 0;
  if (auto found = textures.find(&p); found != textures.end())
    return found->second;
  auto t = surfaceTexture(decodeImage(p.png.data(), p.png.size()).release(),
                          GL_LINEAR);
  if (t)
    textures[&p] = t;
  return t;
}
void TextureCache::clear() {
  for (auto &[_, t] : textures)
    glDeleteTextures(1, &t);
  textures.clear();
}
} // namespace adam::three
