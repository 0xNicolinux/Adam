#include "canvas.hpp"
#include "painter.hpp"
#include <algorithm>
#include <filesystem>

namespace adam {
static constexpr int drawLimit = 1000000;
static void limit(lua_State *l, lua_Debug *) {
  luaL_error(l, "draw instruction limit");
}
static SDL_Texture *texture(std::uintptr_t handle) {
  return reinterpret_cast<SDL_Texture *>(handle);
}
std::uintptr_t Canvas::upload(SDL_Surface *rgba, bool linear) {
  auto *t = SDL_CreateTextureFromSurface(r, rgba);
  check(t != nullptr, SDL_GetError());
  SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(t, linear ? SDL_SCALEMODE_LINEAR
                                    : SDL_SCALEMODE_NEAREST);
  return reinterpret_cast<std::uintptr_t>(t);
}
void Canvas::release(std::uintptr_t t) { SDL_DestroyTexture(texture(t)); }
void Canvas::mesh(const draw::Mesh &m) {
  if (m.index.empty())
    return;
  SDL_SetRenderDrawBlendMode(r, mode);
  auto *data = m.vertices.data();
  if (depth) {
    transformed = m.vertices;
    for (auto &v : transformed)
      v.position = pose.apply(v.position);
    data = transformed.data();
  }
  SDL_RenderGeometry(r, nullptr, data, int(m.vertices.size()), m.index.data(),
                     int(m.index.size()));
}
void Canvas::quad(const draw::Image &image, const draw::Quad &original) {
  auto q = original;
  if (depth) {
    auto &b = q.area;
    auto center = pose.apply({b.x + b.w * .5f, b.y + b.h * .5f});
    b.w *= pose.zoom;
    b.h *= pose.zoom;
    b.x = center.x - b.w * .5f;
    b.y = center.y - b.h * .5f;
    q.angle += pose.angle;
  }
  auto *t = texture(image.handle);
  SDL_SetTextureBlendMode(t, mode);
  SDL_SetTextureColorModFloat(t, q.tint.r, q.tint.g, q.tint.b);
  SDL_SetTextureAlphaModFloat(t, q.tint.a);
  if (!q.flip && !q.angle)
    SDL_RenderTexture(r, t, &q.source, &q.area);
  else
    SDL_RenderTextureRotated(r, t, &q.source, &q.area, q.angle, nullptr,
                             q.flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
}
void Canvas::pixelText(float x, float y, const char *text, unsigned color,
                       int scale) {
  auto point = pose.apply({x, y});
  drawText(r, point.x, point.y, text, color, float(scale) * pose.zoom);
}
float Canvas::scale() {
  int w = 0, h = 0;
  SDL_RendererLogicalPresentation mode;
  SDL_FRect area{};
  SDL_GetRenderLogicalPresentation(r, &w, &h, &mode);
  SDL_GetRenderLogicalPresentationRect(r, &area);
  return w > 0 && area.w > 0 ? area.w / w : 1;
}
void Canvas::open(SDL_Renderer *renderer, const std::string &dir,
                  const J &scene) {
  r = renderer;
  kit.reset(new draw::Toolkit(*this, dir)); // base privada: sem make_unique
  kit->preload(scene);
  lua.reset();
  auto path = dir + "/draw.lua";
  if (!std::filesystem::exists(path))
    return;
  lua = newLua();
  auto *l = lua.get();
  openSandbox(l);
  loadApi(l);
  bind(l);
  limitInstructions(l, limit, drawLimit);
  runFile(l, path, "draw.lua error");
}
bool Canvas::draw(const J &state) {
  if (!lua)
    return false;
  mode = SDL_BLENDMODE_BLEND;
  kit->frame(state);
  auto *l = lua.get();
  limitInstructions(l, limit, drawLimit);
  lua_getglobal(l, "draw");
  push(l, state);
  call(l, 1, 0, "draw.lua error");
  return true;
}
void Canvas::reload(const std::string &dir, const J &state) {
  // Keep Lua callback pointers attached to this canvas.
  auto oldBackdrops = std::move(backdrops);
  auto oldKit = std::move(kit);
  auto oldLua = std::move(lua);
  try {
    open(r, dir, state);
    draw(state);
  } catch (...) {
    if (kit)
      kit->release();
    backdrops = std::move(oldBackdrops);
    kit = std::move(oldKit);
    lua = std::move(oldLua);
    throw;
  }
  if (oldKit)
    oldKit->release();
}
void Canvas::clear() {
  backdrops.clear();
  lua.reset();
  if (kit)
    kit->release();
  kit.reset();
}
} // namespace adam
