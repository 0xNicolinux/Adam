// Imagens, céus e camadas de chão: leitura em outra linha de execução e subida em doses.
#include "interno.hpp"

namespace adam {
namespace {
// Cor: alfa pré-multiplicado em luz linear e guardado em sRGB, para a filtragem ser correta.
Pixels colorPixels(const fs::path &file) {
  static const auto toLinear = [] {
    std::array<float, 256> t{};
    for (int i = 0; i < 256; ++i) {
      const float c = float(i) / 255;
      t[size_t(i)] = c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
    }
    return t;
  }();
  static const auto toScreen = [] {
    std::array<Uint8, 4097> t{};
    for (int i = 0; i <= 4096; ++i) {
      const float c = float(i) / 4096;
      t[size_t(i)] = Uint8(std::lround(255 * (c <= .0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - .055f)));
    }
    return t;
  }();
  const auto s = readPixels(file);
  Pixels out{s->w, s->h, {}};
  out.data.resize(size_t(s->w * s->h * 4));
  for (int y = 0; y < s->h; ++y) {
    const auto *p = static_cast<const Uint8 *>(s->pixels) + y * s->pitch;
    auto *q = out.data.data() + size_t(y * s->w * 4);
    for (int x = 0; x < s->w; ++x, p += 4, q += 4) {
      if (p[3] == 255)
        std::memcpy(q, p, 4);
      else {
        const float a = float(p[3]) / 255;
        for (int c = 0; c < 3; ++c)
          q[c] = toScreen[size_t(toLinear[p[c]] * a * 4096)];
        q[3] = p[3];
      }
    }
  }
  return out;
}
// NOME.bc7, de tools/folhas.py: todos os níveis, em blocos de 4 × 4 que a placa lê direto.
// skip: quantos níveis, dos maiores, deixar de fora para poupar memória da placa.
Pixels packedPixels(const fs::path &file, int skip) {
  const auto bytes = readFile(file);
  Uint32 head[4]{};
  check(bytes.size() > 24 && !std::memcmp(bytes.data(), "ADAMBC7\1", 8), "BC7 ilegível: " + textOf(file.filename()));
  std::memcpy(head, bytes.data() + 8, sizeof head);
  check(head[0] && head[1] && head[0] <= 8192 && head[1] <= 8192 && head[0] % 4 == 0 && head[1] % 4 == 0 && head[2] <= 14, "BC7 com medidas inválidas: " + textOf(file.filename()));
  size_t need = 0;
  for (Uint32 l = 0; l < head[2]; ++l)
    need += size_t((std::max(1u, head[0] >> l) + 3) / 4) * ((std::max(1u, head[1] >> l) + 3) / 4) * 16;
  check(need == head[3], "BC7 com medidas inválidas: " + textOf(file.filename()));
  Pixels out{int(head[0]), int(head[1]), inflate(bytes.data() + 24, bytes.size() - 24, need), int(head[2]), int(head[0])};
  size_t drop = 0;
  for (; skip > 0 && out.packed > 3 && out.w % 8 == 0 && out.h % 8 == 0; --skip, --out.packed, out.w /= 2, out.h /= 2)
    drop += size_t(out.w / 4) * size_t(out.h / 4) * 16;
  out.data.erase(out.data.begin(), out.data.begin() + std::ptrdiff_t(drop));
  return out;
}
} // namespace
Pixels plainPixels(const fs::path &file) {
  const auto s = readPixels(file);
  Pixels out{s->w, s->h, {}};
  out.data.resize(size_t(s->w * s->h * 4));
  for (int y = 0; y < s->h; ++y)
    std::memcpy(out.data.data() + size_t(y * s->w * 4), static_cast<const Uint8 *>(s->pixels) + y * s->pitch, size_t(s->w * 4));
  return out;
}
// Acha e lê a imagem. O PNG, quando existe, vale mais que a versão comprimida.
fs::path findPixels(const fs::path &assets, const std::string &name) { return findAsset(assets, name, {".png", ".jpg", ".bc7"}); }
Pixels anyPixels(const fs::path &file, bool color, int skip) {
  return file.empty() ? Pixels{} : file.extension() == ".bc7" ? packedPixels(file, skip) : color ? colorPixels(file) : plainPixels(file);
}
static size_t bytesOf(const std::tuple<SDL_GPUTextureFormat, int, int, int> &s) {
  const auto [format, w, h, levels_] = s;
  const bool packed = format == SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM || format == SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB;
  return size_t(w) * size_t(h) * (packed ? 1 : 4) * 4 / 3;
}
void Stage::Impl::retire(SDL_GPUTexture *t) {
  if (!t)
    return;
  const std::lock_guard hold(idleLock);
  const auto size = sizeOf.at(t);
  if (idleBytes + bytesOf(size) <= 256u << 20) {
    idle[size].push_back(t), idleBytes += bytesOf(size);
    return;
  }
  sizeOf.erase(t);
  SDL_ReleaseGPUTexture(gpu, t);
}
void Stage::Impl::release(Sheet &s) {
  if (s.coming.valid()) // chegou e ninguém usou: também está na placa
    try {
      for (auto *t : s.coming.get().map)
        retire(t);
    } catch (const std::exception &) { // um arquivo ruim já não importa: a imagem está saindo
    }
  for (auto **t : {&s.color, &s.normal, &s.mat})
    retire(*t), *t = nullptr;
  s.asked = s.up = false;
}
int Stage::Impl::sheet(const std::string &name) {
  const auto [it, added] = sheetOf.try_emplace(name, int(sheets.size()));
  if (added) {
    sheets.emplace_back();
    sheets.back().name = name;
  }
  return it->second;
}
SDL_GPUTextureFormat Stage::Impl::formatOf(const Pixels &p, bool color) {
  if (!p.packed)
    return color ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  const auto f = color ? SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
  check(SDL_GPUTextureSupportsFormat(gpu, f, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER), "a placa de vídeo não lê texturas BC7");
  return f;
}
void Stage::Impl::fill(SDL_GPUTexture *t, const Pixels &p, int layer) {
  if (!p.packed)
    return upload(t, p.data.data(), 4, p.w, p.h, layer, true);
  const auto space = truck(Uint32(p.data.size()));
  auto *b = space.first;
  copy(b, p.data.data(), p.data.size(), true);
  auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
  auto *pass = SDL_BeginGPUCopyPass(cmd);
  Uint32 at = 0;
  for (int l = 0; l < p.packed; ++l) {
    const Uint32 lw = Uint32(std::max(1, p.w >> l)), lh = Uint32(std::max(1, p.h >> l)), bw = (lw + 3) / 4, bh = (lh + 3) / 4;
    const SDL_GPUTextureTransferInfo from{b, at, bw * 4, bh * 4};
    const SDL_GPUTextureRegion to{t, Uint32(l), Uint32(layer), 0, 0, 0, lw, lh, 1};
    SDL_UploadToGPUTexture(pass, &from, &to, false);
    at += bw * bh * 16;
  }
  SDL_EndGPUCopyPass(pass);
  SDL_SubmitGPUCommandBuffer(cmd);
  park(space);
}
SDL_GPUTexture *Stage::Impl::image(const Pixels &p, bool color) {
  if (!p.w)
    return nullptr;
  const Uint32 use = SDL_GPU_TEXTUREUSAGE_SAMPLER | (p.packed ? 0 : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
  const std::lock_guard turn_(loading);
  const Size_ size{formatOf(p, color), p.w, p.h, p.packed ? p.packed : levels(p.w, p.h)};
  SDL_GPUTexture *t = nullptr;
  {
    const std::lock_guard hold(idleLock);
    if (const auto it = idle.find(size); it != idle.end() && !it->second.empty())
      t = it->second.back(), it->second.pop_back(), idleBytes -= bytesOf(size);
  }
  if (!t) {
    t = texture(std::get<0>(size), p.w, p.h, use, std::get<3>(size));
    const std::lock_guard hold(idleLock);
    sizeOf[t] = size;
  }
  fill(t, p);
  return t;
}
bool Stage::Impl::ready(int index) {
  auto &s = sheets[size_t(index)];
  s.used = count;
  if (s.up)
    return true;
  if (!s.asked) {
    const auto stem = s.name.substr(0, s.name.rfind('.'));
    const auto file = findPixels(assets, s.name);
    check(!file.empty(), "imagem não encontrada em assets/: " + s.name);
    const auto n = findPixels(assets, stem + "_n"), m = findPixels(assets, stem + "_m");
    const int skip = 2 - much.textures;
    // Lê e já manda para a placa: copiar dezenas de megabytes na linha do jogo custaria quadros.
    s.coming = std::async(std::launch::async, [=, this] {
      Made out;
      auto b = std::async(std::launch::async, [&] { return image(anyPixels(n, false, skip), false); });
      auto c = std::async(std::launch::async, [&] { return image(anyPixels(m, false, skip), false); });
      std::exception_ptr wrong;
      try {
        const auto p = anyPixels(file, true, skip);
        out.map[0] = image(p, true);
        out.w = float(p.w), out.h = float(p.h), out.shrunk = p.packed ? float(p.w) / float(p.full) : 1;
      } catch (...) {
        wrong = std::current_exception();
      }
      for (auto [from, to] : {std::pair{&b, 1}, std::pair{&c, 2}})
        try {
          out.map[size_t(to)] = from->get();
        } catch (...) {
          wrong = std::current_exception();
        }
      if (wrong) { // nada do que já subiu fica perdido na placa
        for (auto *t : out.map)
          retire(t);
        std::rethrow_exception(wrong);
      }
      return out;
    });
    s.asked = true;
  }
  if (live && s.coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return false;
  s.asked = false; // se a leitura falhou, get avisa e uma nova tentativa recomeça
  const auto got = s.coming.get();
  s.color = got.map[0], s.normal = got.map[1], s.mat = got.map[2];
  s.w = got.w, s.h = got.h, s.shrunk = got.shrunk;
  return s.up = true;
}
void Stage::Impl::askLayer(const std::string &name) {
  if (layerOf.contains(name) || layerComing.contains(name))
    return;
  const auto c = findPixels(assets, name), m = findPixels(assets, name + "_n");
  check(!c.empty() && !m.empty(), "terrain: faltam " + name + ".png e " + name + "_n.png em assets/");
  layerComing[name] = std::async(std::launch::async, [c, m] {
    auto relief = std::async(std::launch::async, [&] { return anyPixels(m, false); });
    auto color = anyPixels(c, false);
    return std::array<Pixels, 2>{std::move(color), relief.get()};
  });
}
int Stage::Impl::layer(const std::string &name) {
  if (const auto it = layerOf.find(name); it != layerOf.end())
    return it->second;
  const int at = int(layerOf.size());
  check(at < maxLayers, "terrain: mais de 32 tipos de chão");
  askLayer(name);
  const auto got = layerComing.at(name).get();
  layerComing.erase(name);
  const auto &p = got[0], &q = got[1];
  check(p.w == layerSide && p.h == layerSide && q.w == layerSide && q.h == layerSide, "terrain: " + name + " precisa ter 1024 × 1024");
  if (!groundColor) { // a primeira camada decide o formato de todas
    groundPacked = p.packed > 0;
    const Uint32 use = SDL_GPU_TEXTUREUSAGE_SAMPLER | (groundPacked ? 0 : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    groundColor = texture(formatOf(p, true), layerSide, layerSide, use, 11, maxLayers, SDL_GPU_TEXTURETYPE_2D_ARRAY);
    groundRelief = texture(formatOf(q, false), layerSide, layerSide, use, 11, maxLayers, SDL_GPU_TEXTURETYPE_2D_ARRAY);
  }
  check(groundPacked == (p.packed > 0) && groundPacked == (q.packed > 0), "terrain: " + name + ": as camadas de chão precisam ser todas .png ou todas .bc7");
  fill(groundColor, p, at), fill(groundRelief, q, at);
  return layerOf[name] = at;
}
bool Stage::Impl::askSky(const std::string &name) {
  if (skies.contains(name) || skyComing.contains(name))
    return true;
  if (findAsset(assets, name, {".hdr"}).empty())
    return false;
  skyComing[name] = std::async(std::launch::async, [folder = assets, name] { return readSky(folder, name); });
  return true;
}
Stage::Impl::SkyData Stage::Impl::readSky(const fs::path &assets, const std::string &name) {
  SkyData d;
  auto &s = d.sky;
  const auto file = findAsset(assets, name, {".hdr"});
  check(!file.empty(), "céu não encontrado em assets/: " + name + ".hdr");
  int &iw = d.w, &ih = d.h;
  const auto px = readHdr(file, iw, ih); // rgb em ponto flutuante
  // Harmônicos esféricos da luz do céu. O disco do sol é cortado: ele já é a luz direta.
  for (int y = 0; y < ih; ++y) {
    const float t = (float(y) + .5f) / float(ih) * pi, st = std::sin(t), ct = std::cos(t);
    const float da = 2 * pi / float(iw) * pi / float(ih) * st;
    for (int x = 0; x < iw; ++x) {
      const float a = ((float(x) + .5f) / float(iw) - .5f) * 2 * pi;
      const Vec3 to{std::sin(a) * st, ct, -std::cos(a) * st};
      const float basis[9]{.282095f, .488603f * to.y, .488603f * to.z, .488603f * to.x, 1.092548f * to.x * to.y,
                           1.092548f * to.y * to.z, .315392f * (3 * to.z * to.z - 1), 1.092548f * to.x * to.z,
                           .546274f * (to.x * to.x - to.y * to.y)};
      constexpr float cosine[9]{1, 2.f / 3, 2.f / 3, 2.f / 3, .25f, .25f, .25f, .25f, .25f};
      for (int c = 0; c < 3; ++c) {
        const float v = std::min(px[size_t((y * iw + x) * 3 + c)], 12.f) * da;
        for (int k = 0; k < 9; ++k)
          s.sh[size_t(k)][size_t(c)] += v * basis[k] * cosine[k];
      }
    }
  }
  auto &halves = d.halves;
  halves.resize(size_t(iw * ih * 4));
  for (int i = 0; i < iw * ih; ++i) {
    for (int c = 0; c < 3; ++c)
      halves[size_t(i * 4 + c)] = half(px[size_t(i * 3 + c)]);
    halves[size_t(i * 4 + 3)] = 0x3c00;
  }
  if (const auto photo = findAsset(assets, name + "_foto", {".jpg", ".png"}); !photo.empty()) {
    const auto info = parse(readFile(findAsset(assets, name + "_foto.json", {".json"})), name);
    s.crop = {info.at("u"), info.at("half"), info.at("top"), info.at("bottom")};
    s.peak = info.at("peak");
    d.photo = plainPixels(photo);
  }
  return d;
}
Stage::Impl::Sky &Stage::Impl::sky(const std::string &name) {
  if (const auto it = skies.find(name); it != skies.end())
    return it->second;
  check(askSky(name), "céu não encontrado em assets/: " + name + ".hdr");
  const auto d = skyComing.at(name).get();
  skyComing.erase(name);
  auto s = d.sky;
  constexpr Uint32 use = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
  auto *raw = texture(hdr, d.w, d.h, use, levels(d.w, d.h));
  upload(raw, d.halves.data(), 8, d.w, d.h, 0, true);
  s.map = texture(hdr, envW, envH, use, envLevels);
  auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
  for (int l = 0; l < envLevels; ++l) {
    SDL_GPUColorTargetInfo t{};
    t.texture = s.map, t.mip_level = Uint32(l);
    t.load_op = SDL_GPU_LOADOP_DONT_CARE, t.store_op = SDL_GPU_STOREOP_STORE;
    auto *pass = SDL_BeginGPURenderPass(cmd, &t, 1, nullptr);
    const float k = float(l) / (envLevels - 1);
    const Vec4 p{k * k, 0, 0, 0};
    full(cmd, pass, "filtra", {{raw, around}}, 0, &p, sizeof p);
    SDL_EndGPURenderPass(pass);
  }
  SDL_SubmitGPUCommandBuffer(cmd);
  SDL_ReleaseGPUTexture(gpu, raw);
  if (const auto &p = d.photo; p.w) {
    s.photo = texture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, p.w, p.h, use, levels(p.w, p.h));
    upload(s.photo, p.data.data(), 4, p.w, p.h, 0, true);
  }
  return skies.emplace(name, s).first->second;
}
} // namespace adam
