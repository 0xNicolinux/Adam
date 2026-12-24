#include "canvas.hpp"
#include "commands.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace adam {
static constexpr int instructionsPerFrame = 2'000'000;
static SDL_FColor premultiplied(SDL_FColor c) {
  return {c.r * c.a, c.g * c.a, c.b * c.a, c.a};
}

Screen Screen::of(const J &scene) {
  Screen out;
  if (const auto list = scene.find("smooth"); list != scene.end()) {
    check(*list == false || list->is_array(),
          "scene.json: smooth é uma lista de campos, como [\"cam.x\"], ou false");
    out.smooth.clear();
    if (list->is_array())
      for (const auto &path : *list) {
        check(path.is_string(), "scene.json: smooth só aceita textos, como \"entities.*.x\"");
        out.smooth.push_back(path);
      }
  }
  const auto it = scene.find("screen");
  if (it == scene.end())
    return out;
  check(it->is_object(), "scene.json: screen é um objeto, como {\"w\":320,\"h\":180}");
  for (auto [key, field] : {std::pair{"w", &out.w}, std::pair{"h", &out.h}})
    if (it->contains(key)) {
      const auto &v = (*it)[key];
      check(v.is_number_integer() && v >= 16 && v <= 4096,
            std::string("scene.json: screen.") + key + " vai de 16 a 4096");
      *field = v;
    }
  out.pixel = it->value("pixel", J(false)) == true;
  out.stage = it->value("stage", J(false)) == true;
  return out;
}

Canvas::Pose Canvas::Pose::then(float dx, float dy, float degrees, float by) const {
  Pose p = *this;
  const auto origin = apply({dx, dy});
  p.x = origin.x;
  p.y = origin.y;
  p.zoom *= by;
  p.angle += degrees;
  const float rad = p.angle * std::numbers::pi_v<float> / 180;
  p.c = std::cos(rad) * p.zoom;
  p.s = std::sin(rad) * p.zoom;
  return p;
}

Canvas::Loaded::Loaded(const fs::path &folder)
    : lua(folder, instructionsPerFrame), fonts(folder / "assets") {}

Canvas::Canvas(SDL_Renderer *renderer, fs::path where, Screen size)
    : r(renderer), folder(std::move(where)), screen(size),
      software(std::string(SDL_GetRendererName(renderer)) == SDL_SOFTWARE_RENDERER) {
  now = open();
}
std::unique_ptr<Canvas::Loaded> Canvas::open() {
  auto next = std::make_unique<Loaded>(folder);
  bindCommands(next->lua, *this);
  // Sem draw.lua dá para simular, mas não para ver: draw() avisa.
  if (fs::exists(folder / "draw.lua"))
    next->lua.run("draw.lua");
  return next;
}
void Canvas::begin() {
  float x = 1, y = 1;
  SDL_FRect area{};
  if (SDL_GetRenderLogicalPresentationRect(r, &area) && area.w > 0)
    x = area.w / float(screen.w), y = area.h / float(screen.h);
  if (const float next = std::min(x, y); next > 0 && next != scale) {
    scale = next; // a janela mudou de tamanho: refaz no detalhe novo
    now->texts.clear();
    now->backdrops.clear();
    spare.clear();
  }
  pose = {};
  depth = 0;
  caching = false;
  staging = false;
  layers = 0;
  clip.reset();
  SDL_SetRenderClipRect(r, nullptr);
  mode = Blend::normal;
  SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
  SDL_RenderClear(r);
  ++count;
  sent = false;
  unloadIdle();
  // Textos que mudam (placar, relógio) não acumulam texturas.
  if (now->texts.size() > 256)
    std::erase_if(now->texts, [&](const auto &e) { return e.second.used + 1 < count; });
}
// Acima de 256 MB de imagens, solta as que não aparecem há 10 s, das mais antigas para as mais
// novas. Se voltarem, são lidas de novo.
void Canvas::unloadIdle() {
  constexpr size_t budget = 256u << 20;
  constexpr unsigned long idle = 600;
  while (loaded > budget) {
    auto oldest = now->images.begin();
    for (auto it = now->images.begin(); it != now->images.end(); ++it)
      if (it->second.used < oldest->second.used)
        oldest = it;
    if (oldest == now->images.end() || oldest->second.used + idle > count)
      return;
    loaded -= size_t(oldest->second.w * oldest->second.h) * 4;
    now->images.erase(oldest);
  }
}
void Canvas::draw(const J &state) {
  const J *chosen = lookup(state, "persist.settings.video");
  video = chosen && chosen->is_object() ? *chosen : J::object();
  const J *wanted = lookup(state, "persist.settings.text");
  const float size = wanted && wanted->is_number() ? std::clamp(wanted->get<float>(), .5f, 2.f) : 1;
  if (size != reading) {
    reading = size;
    now->backdrops.clear(); // podem ter texto
  }
  check(fs::exists(folder / "draw.lua"), "falta draw.lua em " + textOf(folder));
  begin();
  try {
    now->lua.call("draw", {&state}, 0);
  } catch (...) {
    SDL_SetRenderTarget(r, nullptr);
    SDL_SetRenderClipRect(r, nullptr);
    throw;
  }
}
Stage &Canvas::theStage() {
  if (!stage)
    stage = std::make_unique<Stage>(r, folder), applied = false;
  return *stage;
}
void Canvas::prepare(const std::function<void(float)> &progress) { theStage().warm(progress); }
void Canvas::waiting(const std::string &title, float done) {
  begin();
  const float unit = float(std::min(screen.w, screen.h)) / 540, w = 300 * unit, x = (float(screen.w) - w) / 2, y = float(screen.h) * .54f;
  TextStyle style;
  style.size = 18 * unit;
  style.align = 1;
  text(float(screen.w) / 2, y - 40 * unit, title, {.92f, .88f, .8f, 1}, style, 0);
  for (const auto &[part, shade] : {std::pair{1.f, Uint8(50)}, std::pair{std::clamp(done, 0.f, 1.f), Uint8(225)}}) {
    const SDL_FRect bar{x, y, w * part, 4 * unit};
    SDL_SetRenderDrawColor(r, shade, shade, shade, 255);
    SDL_RenderFillRect(r, &bar);
  }
}
void Canvas::forget() {
  now->backdrops.clear();
  spare.clear();
}
void Canvas::reload(const J &state) {
  auto old = std::move(now);
  const auto before = loaded;
  loaded = 0;
  stage.reset(); // os assets podem ter mudado
  coming.clear();
  try {
    now = open();
    draw(state);
  } catch (...) {
    now = std::move(old);
    loaded = before;
    throw;
  }
}
void Canvas::message(const std::string &title, const std::string &body) {
  begin();
  const float unit = float(std::min(screen.w, screen.h)) / 540;
  SDL_SetRenderDrawColor(r, 0x2b, 0x2b, 0x2b, 255);
  SDL_RenderClear(r);
  TextStyle style;
  style.font = "bold";
  style.size = 26 * unit;
  text(40 * unit, 40 * unit, title, {1, 1, 1, 1}, style, 0);
  style.font = "sans";
  style.size = 19 * unit;
  style.wrap = int(float(screen.w) - 80 * unit);
  text(40 * unit, 92 * unit, body, {.92f, .88f, .8f, 1}, style, 0);
}

Canvas::Image Canvas::upload(SDL_Surface *surface) const {
  Image out;
  out.texture.reset(SDL_CreateTextureFromSurface(r, surface));
  check(out.texture != nullptr, SDL_GetError());
  out.w = float(surface->w);
  out.h = float(surface->h);
  return out;
}
Canvas::Image Canvas::borrow(int level) {
  auto &pool = spare[level];
  if (!pool.empty()) {
    auto image = std::move(pool.back());
    pool.pop_back();
    return image;
  }
  Image image;
  image.w = std::max(1.f, std::ceil(std::round(float(screen.w) * scale) / float(1 << level)));
  image.h = std::max(1.f, std::ceil(std::round(float(screen.h) * scale) / float(1 << level)));
  image.texture.reset(SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET,
                                        int(image.w), int(image.h)));
  check(image.texture != nullptr, SDL_GetError());
  return image;
}
void Canvas::giveBack(Image &&image, int level) {
  spare[level].push_back(std::move(image));
}
const Canvas::Image &Canvas::soft(bool edge) {
  const std::string key = edge ? "\x1fvinheta" : "\x1fluz";
  if (const auto found = now->images.find(key); found != now->images.end()) {
    found->second.used = count;
    return found->second;
  }
  constexpr int size = 256;
  const SurfacePtr surface(SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32));
  check(surface != nullptr, SDL_GetError());
  for (int y = 0; y < size; ++y) {
    auto *p = static_cast<Uint8 *>(surface->pixels) + y * surface->pitch;
    for (int x = 0; x < size; ++x, p += 4) {
      const float dx = (float(x) + .5f) / (size / 2) - 1, dy = (float(y) + .5f) / (size / 2) - 1;
      const float d = dx * dx + dy * dy;
      const float in = std::max(0.f, 1 - d), out = std::clamp((d - .35f) / 1.65f, 0.f, 1.f);
      p[0] = p[1] = p[2] = p[3] = Uint8(std::lround((edge ? out : in * in) * 255));
    }
  }
  auto &added = now->images.emplace(key, upload(surface.get())).first->second;
  added.used = count;
  return added;
}
const Canvas::Image &Canvas::image(const std::string &name, bool shape,
                                   const std::vector<std::pair<Uint32, Uint32>> &swaps) {
  auto key = shape ? name + "\x1fsilhueta" : name;
  for (const auto &[from, to] : swaps)
    key += '\x1f' + std::to_string(from) + '>' + std::to_string(to);
  if (const auto found = now->images.find(key); found != now->images.end()) {
    found->second.used = count;
    return found->second;
  }
  SurfacePtr surface;
  if (const auto it = coming.find(name); it != coming.end()) {
    surface = it->second.get();
    coming.erase(it);
  } else {
    const auto file = findAsset(folder / "assets", name, {".png", ".jpg", ".jpeg"});
    check(!file.empty(), "imagem não encontrada em assets/: " + name);
    surface = loadImage(file);
  }
  if (!swaps.empty())
    for (int y = 0; y < surface->h; ++y) {
      auto *p = static_cast<Uint8 *>(surface->pixels) + y * surface->pitch;
      for (int x = 0; x < surface->w; ++x, p += 4) {
        if (p[3] != 255) // cores exatas só existem no pixel inteiro
          continue;
        const Uint32 color = Uint32(p[0]) << 16 | Uint32(p[1]) << 8 | p[2];
        for (const auto &[from, to] : swaps)
          if (color == from) {
            p[0] = Uint8(to >> 16), p[1] = Uint8(to >> 8), p[2] = Uint8(to);
            break;
          }
      }
    }
  if (shape) // alfa pré-multiplicado: branco é repetir o alfa nas três cores
    for (int y = 0; y < surface->h; ++y) {
      auto *p = static_cast<Uint8 *>(surface->pixels) + y * surface->pitch;
      for (int x = 0; x < surface->w; ++x, p += 4)
        p[0] = p[1] = p[2] = p[3];
    }
  auto &added = now->images.emplace(key, upload(surface.get())).first->second;
  added.used = count;
  loaded += size_t(added.w * added.h) * 4;
  return added;
}
void Canvas::prefetch(const std::string &name) {
  if (const auto found = now->images.find(name); found != now->images.end()) {
    found->second.used = count;
    return;
  }
  const auto it = coming.find(name);
  if (it == coming.end()) {
    if (coming.size() >= 4) // poucas de cada vez: não disputa o processador com o jogo
      return;
    const auto file = findAsset(folder / "assets", name, {".png", ".jpg", ".jpeg"});
    check(!file.empty(), "imagem não encontrada em assets/: " + name);
    coming[name] = std::async(std::launch::async, [file] { return loadImage(file); });
  } else if (!sent && it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    sent = true, image(name);
}
void Canvas::mesh(const Mesh &m) {
  if (m.index.empty())
    return;
  auto vertices = m.vertices;
  if (depth)
    for (auto &v : vertices)
      v.position = pose.apply(v.position);
  // Com alfa comum, só o modo de multiplicar precisa da cor já multiplicada pelo alfa.
  constexpr SDL_BlendMode modes[] = {SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD,
                                     SDL_BLENDMODE_MUL};
  SDL_SetRenderDrawBlendMode(r, modes[int(mode)]);
  if (mode == Blend::multiply)
    for (auto &v : vertices)
      v.color = premultiplied(v.color);
  const auto same = [](SDL_FColor a, SDL_FColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
  };
  if (vertices.size() == 4 && m.index.size() == 6 && pose.angle == 0) {
    const auto &a = vertices[0], &b = vertices[1], &c = vertices[2], &d = vertices[3];
    if (a.position.y == b.position.y && b.position.x == c.position.x &&
        c.position.y == d.position.y && d.position.x == a.position.x &&
        same(a.color, b.color) && same(a.color, c.color) && same(a.color, d.color)) {
      const SDL_FRect area{std::min(a.position.x, c.position.x),
                           std::min(a.position.y, c.position.y),
                           std::abs(c.position.x - a.position.x),
                           std::abs(c.position.y - a.position.y)};
      SDL_SetRenderDrawColorFloat(r, a.color.r, a.color.g, a.color.b, a.color.a);
      SDL_RenderFillRect(r, &area);
      return;
    }
  }
  // O renderizador por software da SDL 3.4 troca qualquer mistura por BLEND quando dois
  // triângulos formam um retângulo de uma cor só. Uma diferença invisível entre vértices
  // vizinhos impede que ele os reconheça.
  if (software && mode != Blend::normal)
    for (size_t n = 1; n < vertices.size(); n += 2)
      vertices[n].color.a -= 1e-4f;
  SDL_RenderGeometry(r, nullptr, vertices.data(), int(vertices.size()), m.index.data(),
                     int(m.index.size()));
}
void Canvas::quad(const Image &img, Quad q) {
  if (depth) {
    auto &a = q.area;
    const auto center = pose.apply({a.x + a.w / 2, a.y + a.h / 2});
    a.w *= pose.zoom;
    a.h *= pose.zoom;
    a.x = center.x - a.w / 2;
    a.y = center.y - a.h / 2;
    q.angle += pose.angle;
  }
  auto *t = img.texture.get();
  constexpr SDL_BlendMode modes[] = {SDL_BLENDMODE_BLEND_PREMULTIPLIED,
                                     SDL_BLENDMODE_ADD_PREMULTIPLIED, SDL_BLENDMODE_MUL};
  const auto c = premultiplied(q.color);
  SDL_SetTextureBlendMode(t, modes[int(mode)]);
  SDL_SetTextureScaleMode(t, q.nearest ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
  SDL_SetTextureColorModFloat(t, c.r, c.g, c.b);
  SDL_SetTextureAlphaModFloat(t, c.a);
  if (q.area.w > 2 * float(screen.w) || q.area.h > 2 * float(screen.h)) {
    // O desenho por software monta a imagem inteira já ampliada: um capim rente à câmera pediria
    // gigabytes. Em triângulos, só o pedaço que aparece é calculado.
    const Pose at = Pose{}.then(q.area.x + q.area.w / 2, q.area.y + q.area.h / 2, q.angle, 1);
    SDL_Vertex v[4];
    for (int n = 0; n < 4; ++n) {
      const bool right = n == 1 || n == 2, low = n > 1;
      v[n].position = at.apply({(right ? .5f : -.5f) * q.area.w, (low ? .5f : -.5f) * q.area.h});
      v[n].color = c;
      v[n].tex_coord = {(q.source.x + (right != q.flip ? q.source.w : 0)) / img.w,
                        (q.source.y + (low ? q.source.h : 0)) / img.h};
    }
    constexpr int index[] = {0, 1, 2, 0, 2, 3};
    SDL_SetTextureColorModFloat(t, 1, 1, 1);
    SDL_SetTextureAlphaModFloat(t, 1);
    SDL_RenderGeometry(r, t, v, 4, index, 6);
  } else if (q.flip || q.angle != 0)
    SDL_RenderTextureRotated(r, t, &q.source, &q.area, double(q.angle), nullptr,
                             q.flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
  else
    SDL_RenderTexture(r, t, &q.source, &q.area);
}
float Canvas::textScale() const {
  // Degraus de meia oitava: um zoom animado não rasteriza de novo a cada quadro.
  return scale * std::exp2(std::ceil(std::log2(pose.zoom) * 2 - .01f) / 2);
}
void Canvas::text(float x, float y, const std::string &str, SDL_FColor color,
                  TextStyle style, int valign) {
  const float k = textScale();
  style.size *= k;
  style.wrap = int(std::lround(float(style.wrap) * k));
  const auto key = style.font + '\x1f' + std::to_string(style.size) + '\x1f' +
                   std::to_string(style.wrap) + '\x1f' + std::to_string(style.align) +
                   '\x1f' + str;
  auto found = now->texts.find(key);
  if (found == now->texts.end()) {
    const auto surface = now->fonts.render(style, str);
    if (!surface)
      return;
    found = now->texts.emplace(key, upload(surface.get())).first;
  }
  auto &img = found->second;
  img.used = count;
  const float w = img.w / k, h = img.h / k;
  x -= style.align == 1 ? w / 2 : style.align == 2 ? w : 0;
  y -= valign == 1   ? h / 2
       : valign == 2 ? h
       : valign == 3 ? float(now->fonts.measure(style, str).ascent) / k
                     : 0;
  if (!depth) // alinhado ao pixel para os glifos não borrarem
    x = std::round(x * scale) / scale, y = std::round(y * scale) / scale;
  Quad q;
  q.area = {x, y, w, h};
  q.source = {0, 0, img.w, img.h};
  q.color = color;
  quad(img, q);
}
} // namespace adam
