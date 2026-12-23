#include "palco.hpp"
#include "core/json.hpp"
#include "shaders.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <set>
#include <thread>

namespace adam {
namespace {
constexpr float pi = std::numbers::pi_v<float>;
constexpr int mapSide = 2048, envW = 512, envH = 256, envLevels = 7, layerSide = 1024, maxLayers = 32;
constexpr auto hdr = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
constexpr auto depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 unit(Vec3 a) { return a * (1 / std::max(std::sqrt(dot(a, a)), 1e-6f)); }
Mat4 rows(Vec4 a, Vec4 b, Vec4 c, Vec4 d) {
  return {a.x, b.x, c.x, d.x, a.y, b.y, c.y, d.y, a.z, b.z, c.z, d.z, a.w, b.w, c.w, d.w};
}
Mat4 moved(Mat4 m, Vec3 t) { // m * translação
  for (int i = 0; i < 4; ++i)
    m[size_t(12 + i)] += m[size_t(i)] * t.x + m[size_t(4 + i)] * t.y + m[size_t(8 + i)] * t.z;
  return m;
}

struct FrameData { // igual ao bloco Frame de comum.glsl
  Mat4 vp, vpNow, vpOld, sunNear, sunFar;
  Vec4 eye, right, ahead, lens, size, sun, sunColor, env, fog, fogColor, wind, water, waterDeep,
      waterClear, cloud, cloudColor, bounce, misc, sh[9];
};
struct Vertex {
  float x, y, z;
  Sint8 n[4];
  Uint8 w0[4], w1[4];
};
Uint16 half(float f) { // 32 → 16 bits, sem negativos nem infinitos
  f = std::clamp(f, 0.f, 65000.f);
  if (f < 6.2e-5f)
    return Uint16(f / 5.96e-8f);
  int e;
  const float m = std::frexp(f, &e); // m em [.5, 1)
  return Uint16(((e + 14) << 10) + int((m * 2 - 1) * 1024));
}
template <class F> void parallel(int n, F work) {
  const int threads = std::clamp(int(std::thread::hardware_concurrency()), 1, 12);
  std::vector<std::thread> pool;
  for (int t = 0; t < threads; ++t)
    pool.emplace_back([=] {
      for (int i = t; i < n; i += threads)
        work(i);
    });
  for (auto &t : pool)
    t.join();
}
float hash(int x, int y, int z) {
  Uint32 h = Uint32(x) * 374761393u + Uint32(y) * 668265263u + Uint32(z) * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float((h ^ (h >> 16)) & 0xffffff) / float(0xffffff);
}
// Ruído de valor suave que se repete a cada `wrap` células.
float value(float x, float y, float z, int wrap, int seed) {
  const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
  auto s = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
  const float fx = s(x - float(ix)), fy = s(y - float(iy)), fz = s(z - float(iz));
  auto at = [&](int a, int b, int c) {
    auto w = [&](int v) { return ((v % wrap) + wrap) % wrap; };
    return hash(w(ix + a), w(iy + b), w(iz + c) + seed * 977);
  };
  auto l = [](float a, float b, float t) { return a + (b - a) * t; };
  return l(l(l(at(0, 0, 0), at(1, 0, 0), fx), l(at(0, 1, 0), at(1, 1, 0), fx), fy),
           l(l(at(0, 0, 1), at(1, 0, 1), fx), l(at(0, 1, 1), at(1, 1, 1), fx), fy), fz);
}
float worley(float x, float y, float z, int wrap, int seed) { // 1 no centro da célula
  const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
  float best = 9;
  auto w = [&](int v) { return ((v % wrap) + wrap) % wrap; };
  for (int c = -1; c <= 1; ++c)
    for (int b = -1; b <= 1; ++b)
      for (int a = -1; a <= 1; ++a) {
        const int p = w(ix + a), q = w(iy + b), r = w(iz + c) + seed * 131;
        const float dx = float(ix + a) + hash(p, q, r) - x, dy = float(iy + b) + hash(p, q, r + 7001) - y,
                    dz = float(iz + c) + hash(p, q, r + 15013) - z;
        best = std::min(best, dx * dx + dy * dy + dz * dz);
      }
  return 1 - std::min(1.f, std::sqrt(best));
}
struct Pixels { // imagem já decodificada, à espera de subir para a placa
  int w = 0, h = 0;
  std::vector<Uint8> data;
  int packed = 0; // níveis já reduzidos e comprimidos em BC7; 0 é RGBA comum
};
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
Pixels plainPixels(const fs::path &file) {
  const auto s = readPixels(file);
  Pixels out{s->w, s->h, {}};
  out.data.resize(size_t(s->w * s->h * 4));
  for (int y = 0; y < s->h; ++y)
    std::memcpy(out.data.data() + size_t(y * s->w * 4), static_cast<const Uint8 *>(s->pixels) + y * s->pitch, size_t(s->w * 4));
  return out;
}
// NOME.bc7, de tools/folhas.py: todos os níveis, em blocos de 4 × 4 que a placa lê direto.
Pixels packedPixels(const fs::path &file) {
  const auto bytes = readFile(file);
  Uint32 head[4]{};
  check(bytes.size() > 24 && !std::memcmp(bytes.data(), "ADAMBC7\1", 8), "BC7 ilegível: " + textOf(file.filename()));
  std::memcpy(head, bytes.data() + 8, sizeof head);
  check(head[0] && head[1] && head[0] <= 8192 && head[1] <= 8192 && head[0] % 4 == 0 && head[1] % 4 == 0 && head[2] <= 14, "BC7 com medidas inválidas: " + textOf(file.filename()));
  size_t need = 0;
  for (Uint32 l = 0; l < head[2]; ++l)
    need += size_t((std::max(1u, head[0] >> l) + 3) / 4) * ((std::max(1u, head[1] >> l) + 3) / 4) * 16;
  check(need == head[3], "BC7 com medidas inválidas: " + textOf(file.filename()));
  return {int(head[0]), int(head[1]), inflate(bytes.data() + 24, bytes.size() - 24, need), int(head[2])};
}
// Acha e lê a imagem. O PNG, quando existe, vale mais que a versão comprimida.
fs::path findPixels(const fs::path &assets, const std::string &name) { return findAsset(assets, name, {".png", ".jpg", ".bc7"}); }
Pixels anyPixels(const fs::path &file, bool color) {
  return file.empty() ? Pixels{} : file.extension() == ".bc7" ? packedPixels(file) : color ? colorPixels(file) : plainPixels(file);
}
} // namespace

struct Stage::Impl {
  SDL_Renderer *r;
  SDL_GPUDevice *gpu;
  fs::path assets;
  Setup set;
  bool live = false;

  struct Sheet {
    std::string name;
    SDL_GPUTexture *color = nullptr, *normal = nullptr, *mat = nullptr;
    std::future<std::array<Pixels, 3>> coming;
    float w = 1, h = 1;
    bool asked = false;
    unsigned long used = 0;
  };
  struct Sky {
    SDL_GPUTexture *map = nullptr, *photo = nullptr;
    Vec4 crop{0, .5f, 0, 1};
    float peak = 1;
    std::array<std::array<float, 3>, 9> sh{};
  };
  struct SkyData { // o que dá para calcular fora do quadro
    Sky sky;
    int w = 0, h = 0;
    std::vector<Uint16> halves;
    Pixels photo;
  };
  struct Land {
    SDL_GPUBuffer *vertices = nullptr, *indices = nullptr;
    Uint32 count = 0;
    float layers[8]{}, size[8]{};
    float x0 = 0, x1 = 0;
    bool wide = false; // índices de 32 bits
    unsigned long used = 0;
  };
  struct Batch {
    std::vector<Card> cards;
    std::vector<int> sheets;
    unsigned long used = 0;
  };
  std::vector<Sheet> sheets;
  std::map<std::string, int> sheetOf;
  std::map<std::string, std::map<std::string, Figure>> maps;
  std::map<std::string, Sky> skies;
  std::map<std::string, std::future<SkyData>> skyComing;
  std::map<std::string, std::future<std::array<Pixels, 2>>> layerComing;
  std::map<std::string, Land> lands;
  std::map<std::string, Batch> batches;
  std::map<std::string, int> layerOf;
  std::vector<Card> cards;
  std::vector<int> cardSheets;
  std::vector<std::string> groundKeys;
  Batch *open = nullptr;
  unsigned long count = 0;

  std::map<std::string, SDL_GPUShader *> shaders;
  std::map<std::string, SDL_GPUGraphicsPipeline *> pipes;
  SDL_GPUSampler *wrap = nullptr, *edge = nullptr, *point = nullptr, *compare = nullptr, *around = nullptr;
  SDL_GPUTexture *flatNormal = nullptr, *flatMat = nullptr, *black = nullptr, *noise = nullptr, *shape = nullptr;
  SDL_GPUTexture *groundColor = nullptr, *groundRelief = nullptr, *sunMap = nullptr;
  bool groundPacked = false;
  SDL_GPUBuffer *cardBuffer = nullptr;
  SDL_GPUTransferBuffer *cardTransfer = nullptr;
  Uint32 cardRoom = 0;

  // Alvos do tamanho da tela
  int w = 0, h = 0, outW = 0, outH = 0;
  SDL_GPUTexture *depth = nullptr, *linear = nullptr, *ao = nullptr, *aoSoft = nullptr, *mirror = nullptr, *mirrorDepth = nullptr,
                 *color = nullptr, *motion = nullptr, *clouds = nullptr, *history[2]{}, *tiles = nullptr, *sharp = nullptr;
  std::vector<SDL_GPUTexture *> bloom;
  SDL_Texture *out = nullptr;
  int turn = 0;
  bool fresh = true;
  Mat4 lastVp{};
  Vec3 lastEye{};

  Impl(SDL_Renderer *renderer, fs::path folder) : r(renderer), gpu(SDL_GetGPURendererDevice(renderer)), assets(std::move(folder) / "assets") {
    check(gpu, "o palco precisa de uma placa com Vulkan");
    makeSamplers();
    makeNoise();
    const Uint8 n[4]{128, 128, 128, 0}, m[4]{255, 205, 0, 0}, k[4]{0, 0, 0, 0};
    flatNormal = texture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 1, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    flatMat = texture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 1, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    black = texture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 1, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    upload(flatNormal, n, 4, 1, 1), upload(flatMat, m, 4, 1, 1), upload(black, k, 4, 1, 1);
    sunMap = texture(depthFormat, mapSide * 2, mapSide, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
  }
  ~Impl() {
    SDL_WaitForGPUIdle(gpu);
    dropTargets();
    for (auto &s : sheets)
      release(s);
    for (auto &[_, s] : skies)
      SDL_ReleaseGPUTexture(gpu, s.map), SDL_ReleaseGPUTexture(gpu, s.photo);
    for (auto &[_, l] : lands)
      SDL_ReleaseGPUBuffer(gpu, l.vertices), SDL_ReleaseGPUBuffer(gpu, l.indices);
    for (auto *t : {flatNormal, flatMat, black, noise, shape, groundColor, groundRelief, sunMap})
      SDL_ReleaseGPUTexture(gpu, t);
    for (auto *s : {wrap, edge, point, compare, around})
      SDL_ReleaseGPUSampler(gpu, s);
    for (auto &[_, p] : pipes)
      SDL_ReleaseGPUGraphicsPipeline(gpu, p);
    for (auto &[_, s] : shaders)
      SDL_ReleaseGPUShader(gpu, s);
    SDL_ReleaseGPUBuffer(gpu, cardBuffer);
    SDL_ReleaseGPUTransferBuffer(gpu, cardTransfer);
  }

  // --- Recursos
  SDL_GPUTexture *texture(SDL_GPUTextureFormat format, int tw, int th, Uint32 usage, int levels = 1, int layers = 1,
                          SDL_GPUTextureType type = SDL_GPU_TEXTURETYPE_2D) {
    SDL_GPUTextureCreateInfo info{};
    info.type = type;
    info.format = format;
    info.usage = usage;
    info.width = Uint32(tw), info.height = Uint32(th);
    info.layer_count_or_depth = Uint32(layers);
    info.num_levels = Uint32(levels);
    auto *t = SDL_CreateGPUTexture(gpu, &info);
    check(t, SDL_GetError());
    return t;
  }
  void upload(SDL_GPUTexture *t, const void *data, int pixel, int tw, int th, int layer = 0, bool mips = false, int deep = 1) {
    SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(tw * th * deep * pixel), 0};
    auto *b = SDL_CreateGPUTransferBuffer(gpu, &info);
    check(b, SDL_GetError());
    std::memcpy(SDL_MapGPUTransferBuffer(gpu, b, false), data, info.size);
    SDL_UnmapGPUTransferBuffer(gpu, b);
    auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
    auto *pass = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTextureTransferInfo from{b, 0, Uint32(tw), Uint32(th)};
    const SDL_GPUTextureRegion to{t, 0, Uint32(deep > 1 ? 0 : layer), 0, 0, 0, Uint32(tw), Uint32(th), Uint32(deep)};
    SDL_UploadToGPUTexture(pass, &from, &to, false);
    SDL_EndGPUCopyPass(pass);
    if (mips)
      SDL_GenerateMipmapsForGPUTexture(cmd, t);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(gpu, b);
  }
  SDL_GPUBuffer *buffer(const void *data, Uint32 size, Uint32 usage) {
    const SDL_GPUBufferCreateInfo info{usage, size, 0};
    auto *b = SDL_CreateGPUBuffer(gpu, &info);
    check(b, SDL_GetError());
    const SDL_GPUTransferBufferCreateInfo up{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
    auto *t = SDL_CreateGPUTransferBuffer(gpu, &up);
    std::memcpy(SDL_MapGPUTransferBuffer(gpu, t, false), data, size);
    SDL_UnmapGPUTransferBuffer(gpu, t);
    auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
    auto *pass = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTransferBufferLocation from{t, 0};
    const SDL_GPUBufferRegion to{b, 0, size};
    SDL_UploadToGPUBuffer(pass, &from, &to, false);
    SDL_EndGPUCopyPass(pass);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(gpu, t);
    return b;
  }
  void makeSamplers() {
    auto make = [&](SDL_GPUFilter f, SDL_GPUSamplerAddressMode u, SDL_GPUSamplerAddressMode v, float aniso, bool cmp) {
      SDL_GPUSamplerCreateInfo i{};
      i.min_filter = i.mag_filter = f;
      i.mipmap_mode = f == SDL_GPU_FILTER_LINEAR ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
      i.address_mode_u = u, i.address_mode_v = v, i.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
      i.max_lod = 16;
      i.enable_anisotropy = aniso > 1, i.max_anisotropy = aniso;
      i.enable_compare = cmp, i.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
      auto *s = SDL_CreateGPUSampler(gpu, &i);
      check(s, SDL_GetError());
      return s;
    };
    constexpr auto rep = SDL_GPU_SAMPLERADDRESSMODE_REPEAT, cl = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    wrap = make(SDL_GPU_FILTER_LINEAR, rep, rep, 8, false);
    around = make(SDL_GPU_FILTER_LINEAR, rep, cl, 1, false);
    edge = make(SDL_GPU_FILTER_LINEAR, cl, cl, 1, false);
    point = make(SDL_GPU_FILTER_NEAREST, cl, cl, 1, false);
    compare = make(SDL_GPU_FILTER_LINEAR, cl, cl, 1, true);
  }
  void makeNoise() {
    constexpr int n = 512, d = 96;
    std::vector<float> a(n * n), b(n * n);
    parallel(n, [&](int y) {
      for (int x = 0; x < n; ++x) {
        float p = 0, q = 0, amp = .5f;
        for (int o = 0; o < 6; ++o, amp /= 2) {
          const int f = 5 << o;
          const float k = float(f) / n;
          p += amp * value(float(x) * k, float(y) * k, .5f, f, o);
          q += amp * value(float(x) * k, float(y) * k, .5f, f, o + 20);
        }
        a[size_t(y * n + x)] = std::clamp((p - .5f) * 1.5f + .5f, 0.f, 1.f);
        b[size_t(y * n + x)] = std::clamp((q - .5f) * 1.5f + .5f, 0.f, 1.f);
      }
    });
    std::vector<Uint8> px(n * n * 4);
    for (int y = 0; y < n; ++y)
      for (int x = 0; x < n; ++x) {
        auto at = [&](int u, int v) { return b[size_t(((v + n) % n) * n + (u + n) % n)]; };
        auto *p = &px[size_t((y * n + x) * 4)];
        auto to = [](float v) { return Uint8(std::lround(std::clamp(v, 0.f, 1.f) * 255)); };
        p[0] = to(a[size_t(y * n + x)]), p[1] = to(at(x, y));
        p[2] = to(.5f + (at(x + 1, y) - at(x - 1, y)) * 7), p[3] = to(.5f + (at(x, y + 1) - at(x, y - 1)) * 7);
      }
    constexpr Uint32 use = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    noise = texture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, n, n, use, 10);
    upload(noise, px.data(), 4, n, n, 0, true);
    std::vector<Uint8> vol(size_t(d * d * d * 2));
    parallel(d, [&](int z) {
      for (int y = 0; y < d; ++y)
        for (int x = 0; x < d; ++x) {
          const float u = float(x) / d, v = float(y) / d, w_ = float(z) / d;
          float perlin = 0, amp = .55f;
          for (int o = 0; o < 4; ++o, amp *= .5f)
            perlin += amp * value(u * float(4 << o), v * float(4 << o), w_ * float(4 << o), 4 << o, o + 40);
          const float c = worley(u * 4, v * 4, w_ * 4, 4, 1) * .625f + worley(u * 8, v * 8, w_ * 8, 8, 2) * .25f +
                          worley(u * 16, v * 16, w_ * 16, 16, 3) * .125f;
          const float e = worley(u * 6, v * 6, w_ * 6, 6, 4) * .6f + worley(u * 12, v * 12, w_ * 12, 12, 5) * .4f;
          // Perlin dilatado por Worley: massas redondas, com vãos.
          const float base = std::clamp((perlin - (c - 1) * .5f - .28f) / 1.05f, 0.f, 1.f);
          auto *p = &vol[size_t(((z * d + y) * d + x) * 2)];
          p[0] = Uint8(std::lround(base * 255)), p[1] = Uint8(std::lround(std::clamp(e, 0.f, 1.f) * 255));
        }
    });
    shape = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, d, d, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, d, SDL_GPU_TEXTURETYPE_3D);
    upload(shape, vol.data(), 2, d, d, 0, false, d);
  }
  void release(Sheet &s) {
    if (s.coming.valid())
      s.coming.wait();
    for (auto **t : {&s.color, &s.normal, &s.mat})
      SDL_ReleaseGPUTexture(gpu, *t), *t = nullptr;
    s.asked = false;
  }
  int sheet(const std::string &name) {
    const auto [it, added] = sheetOf.try_emplace(name, int(sheets.size()));
    if (added) {
      sheets.emplace_back();
      sheets.back().name = name;
    }
    return it->second;
  }
  static int levels(int a, int b) { return int(std::floor(std::log2(float(std::max(a, b))))) + 1; }
  SDL_GPUTextureFormat formatOf(const Pixels &p, bool color) {
    if (!p.packed)
      return color ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    const auto f = color ? SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
    check(SDL_GPUTextureSupportsFormat(gpu, f, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER), "a placa de vídeo não lê texturas BC7");
    return f;
  }
  // Sobe todos os níveis: prontos, se vierem comprimidos; senão, a placa faz as reduções.
  void fill(SDL_GPUTexture *t, const Pixels &p, int layer = 0) {
    if (!p.packed)
      return upload(t, p.data.data(), 4, p.w, p.h, layer, true);
    const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(p.data.size()), 0};
    auto *b = SDL_CreateGPUTransferBuffer(gpu, &info);
    check(b, SDL_GetError());
    std::memcpy(SDL_MapGPUTransferBuffer(gpu, b, false), p.data.data(), p.data.size());
    SDL_UnmapGPUTransferBuffer(gpu, b);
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
    SDL_ReleaseGPUTransferBuffer(gpu, b);
  }
  SDL_GPUTexture *image(const Pixels &p, bool color) {
    if (!p.w)
      return nullptr;
    const Uint32 use = SDL_GPU_TEXTUREUSAGE_SAMPLER | (p.packed ? 0 : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    auto *t = texture(formatOf(p, color), p.w, p.h, use, p.packed ? p.packed : levels(p.w, p.h));
    fill(t, p);
    return t;
  }
  // Lê em outra linha de execução. Na janela a figura aparece quando chega; na captura, espera.
  bool ready(int index) {
    auto &s = sheets[size_t(index)];
    s.used = count;
    if (s.color)
      return true;
    if (!s.asked) {
      const auto stem = s.name.substr(0, s.name.rfind('.'));
      const auto file = findPixels(assets, s.name);
      check(!file.empty(), "imagem não encontrada em assets/: " + s.name);
      const auto n = findPixels(assets, stem + "_n"), m = findPixels(assets, stem + "_m");
      s.coming = std::async(std::launch::async, [=] {
        std::array<Pixels, 3> p;
        auto b = std::async(std::launch::async, [&] { return anyPixels(n, false); });
        auto c = std::async(std::launch::async, [&] { return anyPixels(m, false); });
        p[0] = anyPixels(file, true);
        p[1] = b.get(), p[2] = c.get();
        return p;
      });
      s.asked = true;
    }
    if (live && s.coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
      return false;
    const auto p = s.coming.get();
    s.w = float(p[0].w), s.h = float(p[0].h);
    s.color = image(p[0], true), s.normal = image(p[1], false), s.mat = image(p[2], false);
    return true;
  }
  void askLayer(const std::string &name) {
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
  int layer(const std::string &name) {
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
  bool askSky(const std::string &name) {
    if (skies.contains(name) || skyComing.contains(name))
      return true;
    if (findAsset(assets, name, {".hdr"}).empty())
      return false;
    skyComing[name] = std::async(std::launch::async, [folder = assets, name] { return readSky(folder, name); });
    return true;
  }
  static SkyData readSky(const fs::path &assets, const std::string &name) {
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
  Sky &sky(const std::string &name) {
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
      full(cmd, pass, "filtra", hdr, {{raw, around}}, 0, &p, sizeof p);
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

  // --- Shaders e pipelines, montados no primeiro uso
  SDL_GPUShader *shader(const std::string &name, int samplers, int buffers, int uniforms) {
    if (const auto it = shaders.find(name); it != shaders.end())
      return it->second;
    for (const auto &code : shaderCodes)
      if (name == code.name) {
        SDL_GPUShaderCreateInfo i{};
        i.code = code.data, i.code_size = code.size, i.entrypoint = "main";
        i.format = SDL_GPU_SHADERFORMAT_SPIRV;
        i.stage = name.ends_with(".vert") ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
        i.num_samplers = Uint32(samplers), i.num_storage_buffers = Uint32(buffers), i.num_uniform_buffers = Uint32(uniforms);
        auto *s = SDL_CreateGPUShader(gpu, &i);
        check(s, "shader " + name + ": " + SDL_GetError());
        return shaders[name] = s;
      }
    fail("shader ausente: " + name);
  }
  struct Shape_ {
    std::vector<SDL_GPUTextureFormat> targets;
    bool deep = false, write = false, blend = false, mesh = false, keepAlpha = false, bias = false;
    SDL_GPUCompareOp op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
  };
  SDL_GPUGraphicsPipeline *pipe(const std::string &key, SDL_GPUShader *vs, SDL_GPUShader *fs_, const Shape_ &o) {
    if (const auto it = pipes.find(key); it != pipes.end())
      return it->second;
    SDL_GPUGraphicsPipelineCreateInfo i{};
    i.vertex_shader = vs, i.fragment_shader = fs_;
    i.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    const SDL_GPUVertexBufferDescription vb{0, sizeof(Vertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    const SDL_GPUVertexAttribute at[]{{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0},
                                      {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_BYTE4_NORM, 12},
                                      {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 16},
                                      {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 20}};
    if (o.mesh)
      i.vertex_input_state = {&vb, 1, at, 4};
    std::vector<SDL_GPUColorTargetDescription> c;
    for (const auto f : o.targets) {
      SDL_GPUColorTargetDescription d{};
      d.format = f;
      if (o.blend) {
        auto &b = d.blend_state;
        b.enable_blend = true;
        // O movimento não é pré-multiplicado; a cor é.
        b.src_color_blendfactor = c.empty() ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        b.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        b.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE, b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        b.color_blend_op = b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
      }
      c.push_back(d);
    }
    i.target_info.color_target_descriptions = c.data(), i.target_info.num_color_targets = Uint32(c.size());
    if (o.deep) {
      i.target_info.has_depth_stencil_target = true, i.target_info.depth_stencil_format = depthFormat;
      i.depth_stencil_state.enable_depth_test = true, i.depth_stencil_state.enable_depth_write = o.write;
      i.depth_stencil_state.compare_op = o.op;
    }
    i.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    i.rasterizer_state.enable_depth_clip = !o.bias;
    if (o.bias) {
      i.rasterizer_state.enable_depth_bias = true;
      i.rasterizer_state.depth_bias_slope_factor = 1.5f, i.rasterizer_state.depth_bias_constant_factor = 1;
    }
    auto *p = SDL_CreateGPUGraphicsPipeline(gpu, &i);
    check(p, "palco, " + key + ": " + SDL_GetError());
    return pipes[key] = p;
  }
  // Passada de tela cheia. frame: 1 quando o shader usa o bloco Frame.
  void full(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::string &name, SDL_GPUTextureFormat target,
            const std::vector<SDL_GPUTextureSamplerBinding> &in, int frame, const void *extra, Uint32 size, bool blend = false,
            bool deep = false, bool two = false) {
    Shape_ o;
    o.targets = {target};
    if (two)
      o.targets.push_back(hdr);
    o.blend = blend, o.deep = deep;
    const std::string key = name + std::to_string(target) + (blend ? "m" : "") + (deep ? "p" : "") + (two ? "2" : "");
    SDL_BindGPUGraphicsPipeline(pass, pipe(key, shader("tela.vert", 0, 0, 0), shader(name + ".frag", int(in.size()), 0, frame + (size ? 1 : 0)), o));
    if (!in.empty())
      SDL_BindGPUFragmentSamplers(pass, 0, in.data(), Uint32(in.size()));
    if (size)
      SDL_PushGPUFragmentUniformData(cmd, Uint32(frame), extra, size);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
  }

  // --- Alvos
  void dropTargets() {
    for (auto **t : {&depth, &linear, &ao, &aoSoft, &mirror, &mirrorDepth, &color, &motion, &clouds, &history[0], &history[1], &tiles, &sharp})
      SDL_ReleaseGPUTexture(gpu, *t), *t = nullptr;
    for (auto *t : bloom)
      SDL_ReleaseGPUTexture(gpu, t);
    bloom.clear();
    if (out)
      SDL_DestroyTexture(out), out = nullptr;
  }
  void targets(int nw, int nh, float quality) {
    const int iw = std::max(16, int(std::lround(float(nw) * quality))), ih = std::max(16, int(std::lround(float(nh) * quality)));
    if (out && outW == nw && outH == nh && w == iw && h == ih)
      return;
    dropTargets();
    outW = nw, outH = nh, w = iw, h = ih;
    fresh = true;
    constexpr Uint32 use = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, deep = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    depth = texture(depthFormat, w, h, deep);
    linear = texture(SDL_GPU_TEXTUREFORMAT_R32_FLOAT, w, h, use);
    ao = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, w, h, use), aoSoft = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, w, h, use);
    mirror = texture(hdr, w / 2, h / 2, use), mirrorDepth = texture(depthFormat, w / 2, h / 2, deep);
    color = texture(hdr, w, h, use), motion = texture(hdr, w, h, use);
    clouds = texture(hdr, w / 2, h / 2, use);
    history[0] = texture(hdr, w, h, use), history[1] = texture(hdr, w, h, use);
    tiles = texture(SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, std::max(1, w / 20), std::max(1, h / 20), use);
    sharp = texture(hdr, w, h, use);
    for (int n = 1; n <= 7 && (h >> n) > 3; ++n)
      bloom.push_back(texture(hdr, std::max(1, w >> n), std::max(1, h >> n), use));
    out = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, nw, nh);
    check(out, SDL_GetError());
  }

  // --- Câmera e quadro
  Mat4 projection(const Setup &s, float jx, float jy, float aspect) const {
    const float fx = s.focal / (halfW()), fy = s.focal / (halfH());
    const Vec3 right{std::cos(s.yaw), 0, std::sin(s.yaw)}, ahead{std::sin(s.yaw), 0, -std::cos(s.yaw)};
    const float shift = -fy * std::tan(s.pitch), c = std::cos(s.roll), n = std::sin(s.roll);
    // x' = x c − y n / aspecto; y' = x n aspecto + y c
    Vec4 x{right.x * fx, 0, right.z * fx, 0}, y{ahead.x * shift, fy, ahead.z * shift, 0};
    Vec4 a{x.x * c - y.x * n / aspect + ahead.x * jx, -y.y * n / aspect, x.z * c - y.z * n / aspect + ahead.z * jx, 0};
    Vec4 b{x.x * n * aspect + y.x * c + ahead.x * jy, y.y * c, x.z * n * aspect + y.z * c + ahead.z * jy, 0};
    return rows(a, b, {0, 0, 0, near_}, {ahead.x, 0, ahead.z, 0});
  }
  static constexpr float near_ = .5f;
  float logicalW = 960, logicalH = 540;
  float halfW() const { return logicalW / 2; }
  float halfH() const { return logicalH / 2; }

  Mat4 sunMatrix(float size, float at) const {
    const Vec3 l = unit(set.sun), side = unit(cross({0, 1, 0}, l)), up = cross(l, side);
    const Vec3 ahead{std::sin(set.yaw), 0, -std::cos(set.yaw)};
    Vec3 c = set.eye + ahead * at;
    c.y = std::max(0.f, c.y - at * .35f);
    // Anda de texel em texel: a sombra não ferve quando a câmera se move.
    const float texel = 2 * size / mapSide;
    const float u = std::floor(dot(c, side) / texel) * texel, v = std::floor(dot(c, up) / texel) * texel;
    const Vec3 e = set.eye;
    const float eu = dot(e, side) - u, ev = dot(e, up) - v, range = size * 4 + 200, el = dot(e, l) - dot(c, l);
    return rows({side.x / size, side.y / size, side.z / size, eu / size}, {up.x / size, up.y / size, up.z / size, ev / size},
                {-l.x / range / 2, -l.y / range / 2, -l.z / range / 2, .5f - el / range / 2}, {0, 0, 0, 1});
  }
  FrameData frame(float jx, float jy, int index) {
    const auto &s = set;
    FrameData f{};
    const float aspect = float(w) / float(h);
    f.vpNow = projection(s, 0, 0, aspect);
    f.vp = projection(s, jx * 2 / float(w), jy * 2 / float(h), aspect);
    if (live && !fresh)
      f.vpOld = moved(lastVp, s.eye - lastEye);
    else
      f.vpOld = moved(f.vpNow, s.speed * s.dt);
    f.sunNear = sunMatrix(s.shadowNear, s.shadowAt), f.sunFar = sunMatrix(s.shadowFar, s.shadowFar * .8f);
    f.eye = {s.eye.x, s.eye.y, s.eye.z, s.time};
    f.right = {std::cos(s.yaw), 0, std::sin(s.yaw), s.focal / halfW()};
    f.ahead = {std::sin(s.yaw), 0, -std::cos(s.yaw), s.focal / halfH()};
    f.lens = {-f.ahead.w * std::tan(s.pitch), std::cos(s.roll), std::sin(s.roll), near_};
    f.size = {float(w), float(h), 1 / float(w), 1 / float(h)};
    const auto l = unit(s.sun);
    f.sun = {l.x, l.y, l.z, s.sunSize};
    f.sunColor = {s.sunColor.x, s.sunColor.y, s.sunColor.z, s.cloudShade};
    f.env = {s.yawA, s.yawB, s.skyB.empty() ? 0 : s.skyMix, s.skyPower};
    f.fog = {s.fog, s.fogDrop, s.fogStart, s.fogMax};
    f.fogColor = {s.fogTint.x, s.fogTint.y, s.fogTint.z, s.halo};
    f.wind = {s.wind.x, s.wind.y, s.wind.z, 0};
    f.water = {s.level, s.waves, s.foam, s.water ? 1.f : 0.f};
    f.waterDeep = {s.deep.x, s.deep.y, s.deep.z, s.ripple};
    f.waterClear = {s.clear.x, s.clear.y, s.clear.z, 0};
    f.cloud = {s.cloudBase, s.cloudTop, s.cover, s.dense};
    f.cloudColor = {s.cloudTint.x, s.cloudTint.y, s.cloudTint.z, s.cloudSize};
    f.bounce = {s.bounce.x, s.bounce.y, s.bounce.z, s.wet};
    f.misc = {float(index), 0, s.exposure, s.sunDisc};
    // Gira os harmônicos de cada céu em torno do eixo vertical e mistura os dois.
    auto addSky = [&](const Sky &k, float yaw, float power) {
      const float a = yaw * 2 * pi, c = std::cos(a), n = std::sin(a), c2 = std::cos(2 * a), n2 = std::sin(2 * a);
      for (int q = 0; q < 3; ++q) {
        auto g = [&](int i) { return k.sh[size_t(i)][size_t(q)] * power; };
        float o[9];
        const float x1 = g(3), z1 = g(2);
        o[0] = g(0), o[1] = g(1), o[3] = x1 * c + z1 * n, o[2] = -x1 * n + z1 * c;
        o[4] = g(4) * c + g(5) * n, o[5] = -g(4) * n + g(5) * c;
        // Os três restantes, em função de y²: separa a parte que não gira da que gira duas vezes.
        const float A = g(6) * .315392f, B = g(7) * 1.092548f, C = g(8) * .546274f;
        // f = A(3z² − 1) + B xz + C(x² − y²). Só x² − z² e xz mudam com o giro.
        const float d1 = (C - 3 * A) / 2, r1 = d1 * c2 + B * n2 / 2, r2 = B * c2 - 2 * d1 * n2;
        const float a2 = (A + C - 2 * r1) / 4;
        o[6] = a2 / .315392f, o[7] = r2 / 1.092548f, o[8] = (A + C - a2) / .546274f;
        float *to[9];
        for (int i = 0; i < 9; ++i)
          to[i] = q == 0 ? &f.sh[i].x : q == 1 ? &f.sh[i].y : &f.sh[i].z;
        for (int i = 0; i < 9; ++i)
          *to[i] += o[i];
      }
    };
    if (!s.skyA.empty())
      addSky(sky(s.skyA), s.yawA, s.skyPower * (1 - f.env.z));
    if (f.env.z > 0)
      addSky(sky(s.skyB), s.yawB, s.skyPower * f.env.z);
    return f;
  }

  // --- Figuras: junta, ordena de trás para a frente e manda para a placa
  struct Run {
    int sheet; // −1: sem imagem
    Uint32 first, count;
  };
  std::vector<Run> sorted, airy, solid; // na ordem de mistura; airy: fumaça e riscos próximos; solid: agrupadas por folha
  void prepare() {
    std::vector<std::pair<const Card *, int>> list;
    auto add = [&](const std::vector<Card> &c, const std::vector<int> &s) {
      for (size_t i = 0; i < c.size(); ++i)
        list.emplace_back(&c[i], s[i]);
    };
    add(cards, cardSheets);
    for (auto &[_, b] : batches)
      if (b.used == count)
        add(b.cards, b.sheets);
    const Vec3 right{std::cos(set.yaw), 0, std::sin(set.yaw)}, ahead{std::sin(set.yaw), 0, -std::cos(set.yaw)};
    struct Item {
      float d;
      const Card *c;
      int s;
    };
    std::vector<Item> seen, smoke, casts; // também o que está fora da tela e pode jogar sombra
    const float fx = set.focal / halfW();
    for (const auto &[c, s] : list) {
      const Vec3 p = Vec3{c->at.x, c->at.y, c->at.z} - set.eye;
      const float d = dot(p, ahead), x = dot(p, right);
      const float reach = c->kind.w > 1.5f ? 1e4f : std::hypot(std::max(std::abs(c->rect.x), std::abs(c->rect.x + c->rect.z)), std::max(std::abs(c->rect.y), std::abs(c->rect.y + c->rect.w)));
      if (d < -reach || d > 9000)
        continue;
      if (s >= 0 && !ready(s))
        continue;
      const bool visible = d > near_ && std::abs(x) * fx < d * 1.03f + reach * fx;
      if (visible)
        (c->kind.w > .3f && d < 400 ? smoke : seen).push_back({d, c, s});
      if (s >= 0 && c->kind.w == 0 && d < set.shadowFar * 2 && std::abs(x) < set.shadowFar * 1.6f)
        casts.push_back({d, c, s});
    }
    for (auto *v : {&seen, &smoke})
      std::stable_sort(v->begin(), v->end(), [](const Item &a, const Item &b) { return a.d > b.d; });
    std::stable_sort(casts.begin(), casts.end(), [](const Item &a, const Item &b) { return a.s < b.s; });
    std::vector<Card> all;
    all.reserve(seen.size() + smoke.size() + casts.size());
    auto runs = [&](const std::vector<Item> &from, std::vector<Run> &to) {
      to.clear();
      for (const auto &i : from) {
        if (to.empty() || to.back().sheet != i.s)
          to.push_back({i.s, Uint32(all.size()), 0});
        all.push_back(*i.c);
        if (i.s >= 0) { // de pixels da folha para 0 a 1
          const auto &q = sheets[size_t(i.s)];
          auto &uv = all.back().uv;
          uv = {uv.x / q.w, uv.y / q.h, uv.z / q.w, uv.w / q.h};
        }
        ++to.back().count;
      }
    };
    runs(seen, sorted), runs(smoke, airy), runs(casts, solid);
    drawnCards = int(seen.size() + smoke.size());
    const Uint32 size = Uint32(std::max<size_t>(all.size(), 64) * sizeof(Card));
    if (size > cardRoom) {
      SDL_ReleaseGPUBuffer(gpu, cardBuffer), SDL_ReleaseGPUTransferBuffer(gpu, cardTransfer);
      cardRoom = size * 2;
      const SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, cardRoom, 0};
      const SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, cardRoom, 0};
      cardBuffer = SDL_CreateGPUBuffer(gpu, &b), cardTransfer = SDL_CreateGPUTransferBuffer(gpu, &t);
      check(cardBuffer && cardTransfer, SDL_GetError());
    }
    if (all.empty())
      return;
    std::memcpy(SDL_MapGPUTransferBuffer(gpu, cardTransfer, true), all.data(), all.size() * sizeof(Card));
    SDL_UnmapGPUTransferBuffer(gpu, cardTransfer);
    auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
    auto *pass = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTransferBufferLocation from{cardTransfer, 0};
    const SDL_GPUBufferRegion to{cardBuffer, 0, Uint32(all.size() * sizeof(Card))};
    SDL_UploadToGPUBuffer(pass, &from, &to, true);
    SDL_EndGPUCopyPass(pass);
    SDL_SubmitGPUCommandBuffer(cmd);
  }
  int drawnCards = 0;

  // --- Passadas
  SDL_GPUTextureSamplerBinding skyOf(const std::string &name) { return {name.empty() ? black : sky(name).map, around}; }
  void land(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, float mode, bool shade) {
    for (const auto &key : groundKeys) {
      const auto &l = lands.at(key);
      const Vec4 v{0, mode, 0, 0};
      SDL_PushGPUVertexUniformData(cmd, 1, &v, sizeof v);
      if (shade) {
        Vec4 p[5]{v, {l.layers[0], l.layers[1], l.layers[2], l.layers[3]}, {l.layers[4], l.layers[5], l.layers[6], l.layers[7]},
                  {l.size[0], l.size[1], l.size[2], l.size[3]}, {l.size[4], l.size[5], l.size[6], l.size[7]}};
        SDL_PushGPUFragmentUniformData(cmd, 1, p, sizeof p);
      }
      const SDL_GPUBufferBinding vb{l.vertices, 0}, ib{l.indices, 0};
      SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
      SDL_BindGPUIndexBuffer(pass, &ib, l.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
      SDL_DrawGPUIndexedPrimitives(pass, l.count, 1, 0, 0, 0);
    }
  }
  void figures(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::vector<Run> &runs, float mode, int lit) {
    SDL_BindGPUVertexStorageBuffers(pass, 0, &cardBuffer, 1);
    SDL_BindGPUFragmentStorageBuffers(pass, 0, &cardBuffer, 1);
    for (const auto &run : runs) {
      if (run.sheet < 0 && lit < 1)
        continue;
      SDL_GPUTextureSamplerBinding in[3]{{black, wrap}, {flatNormal, wrap}, {flatMat, wrap}};
      if (run.sheet >= 0) {
        const auto &s = sheets[size_t(run.sheet)];
        in[0].texture = s.color;
        if (s.normal)
          in[1].texture = s.normal;
        if (s.mat)
          in[2].texture = s.mat;
      }
      SDL_BindGPUFragmentSamplers(pass, 0, in, 3);
      const Vec4 p{float(run.first), mode, 0, 0};
      SDL_PushGPUVertexUniformData(cmd, 1, &p, sizeof p);
      SDL_DrawGPUPrimitives(pass, 6, run.count, 0, 0);
    }
  }
  void uniforms(SDL_GPUCommandBuffer *cmd, const FrameData &f) {
    SDL_PushGPUVertexUniformData(cmd, 0, &f, sizeof f);
    SDL_PushGPUFragmentUniformData(cmd, 0, &f, sizeof f);
  }
  static SDL_GPUColorTargetInfo target(SDL_GPUTexture *t, bool clear = false, bool keep = false) {
    SDL_GPUColorTargetInfo c{};
    c.texture = t;
    c.load_op = keep ? SDL_GPU_LOADOP_LOAD : clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_DONT_CARE;
    c.store_op = SDL_GPU_STOREOP_STORE;
    c.cycle = !keep;
    return c;
  }
  static SDL_GPUDepthStencilTargetInfo deepTarget(SDL_GPUTexture *t, float clear, bool keep) {
    SDL_GPUDepthStencilTargetInfo d{};
    d.texture = t, d.clear_depth = clear;
    d.load_op = keep ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    d.store_op = SDL_GPU_STOREOP_STORE;
    d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    d.cycle = !keep;
    return d;
  }
  // As nuvens entram por cima da cena pronta. Fumaça e riscos próximos não têm profundidade para se
  // defender delas, então vêm depois, a não ser que a câmera esteja dentro da camada.
  bool smokeLast() const { return set.dense > 0 && !airy.empty() && (set.eye.y < set.cloudBase || set.eye.y > set.cloudTop); }
  void paint(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::vector<Run> &runs, bool mirrored) {
    Shape_ m;
    m.targets = {hdr};
    if (!mirrored)
      m.targets.push_back(hdr);
    m.deep = m.blend = true, m.write = mirrored;
    SDL_BindGPUGraphicsPipeline(pass, pipe(mirrored ? "cartaor" : "cartao", shader("cartao.vert", 0, 1, 2), shader("cartao.frag", 9, 1, 1), m));
    const SDL_GPUTextureSamplerBinding in[]{skyOf(set.skyA), skyOf(set.skyB.empty() ? set.skyA : set.skyB), {sunMap, compare}, {aoSoft, point}, {noise, wrap}, {linear, point}};
    SDL_BindGPUFragmentSamplers(pass, 3, in, 6);
    figures(cmd, pass, runs, 0, 1);
  }
  // Céu, chão, água e figuras num par de alvos: a cena ou o reflexo dela.
  void scene(SDL_GPUCommandBuffer *cmd, const FrameData &f, bool mirrored) {
    SDL_GPUColorTargetInfo c[2]{target(mirrored ? mirror : color, true), target(motion, true)};
    const auto d = deepTarget(mirrored ? mirrorDepth : depth, 0, !mirrored);
    // No reflexo o alvo de movimento não é usado, mas o par precisa ter o mesmo tamanho.
    auto *pass = SDL_BeginGPURenderPass(cmd, c, mirrored ? 1 : 2, &d);
    uniforms(cmd, f);
    const auto a = skyOf(set.skyA), b = skyOf(set.skyB.empty() ? set.skyA : set.skyB);
    Shape_ o;
    o.targets = {hdr};
    if (!mirrored)
      o.targets.push_back(hdr);
    o.deep = true;
    const std::string tag = mirrored ? "r" : "";
    if (!set.skyA.empty()) {
      const auto &ka = sky(set.skyA), &kb = sky(set.skyB.empty() ? set.skyA : set.skyB);
      const Vec4 p[3]{ka.crop, kb.crop, {ka.photo ? ka.peak : 0, kb.photo ? kb.peak : 0, 0, 0}};
      const SDL_GPUTextureSamplerBinding in[]{{ka.photo ? ka.photo : black, edge}, {kb.photo ? kb.photo : black, edge}, a, b};
      SDL_BindGPUGraphicsPipeline(pass, pipe("ceu" + tag, shader("tela.vert", 0, 0, 0), shader("ceu.frag", 4, 0, 2), o));
      SDL_BindGPUFragmentSamplers(pass, 0, in, 4);
      SDL_PushGPUFragmentUniformData(cmd, 1, p, sizeof p);
      SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    }
    if (!groundKeys.empty()) {
      Shape_ m = o;
      m.mesh = true, m.write = true;
      SDL_BindGPUGraphicsPipeline(pass, pipe("terreno" + tag, shader("terreno.vert", 0, 0, 2), shader("terreno.frag", 7, 0, 2), m));
      const SDL_GPUTextureSamplerBinding in[]{{groundColor, wrap}, {groundRelief, wrap}, a, b, {sunMap, compare}, {aoSoft, point}, {noise, wrap}};
      SDL_BindGPUFragmentSamplers(pass, 0, in, 7);
      land(cmd, pass, 0, true);
    }
    if (set.water && !mirrored) {
      Shape_ m = o;
      m.blend = true, m.write = true;
      SDL_BindGPUGraphicsPipeline(pass, pipe("agua", shader("agua.vert", 0, 0, 2), shader("agua.frag", 6, 0, 1), m));
      const SDL_GPUTextureSamplerBinding in[]{{mirror, edge}, {linear, point}, a, b, {sunMap, compare}, {noise, wrap}};
      SDL_BindGPUFragmentSamplers(pass, 0, in, 6);
      SDL_DrawGPUPrimitives(pass, 220 * 180 * 6, 1, 0, 0);
    }
    paint(cmd, pass, sorted, mirrored);
    if (mirrored || !smokeLast())
      paint(cmd, pass, airy, mirrored);
    SDL_EndGPURenderPass(pass);
  }
  void render(SDL_GPUCommandBuffer *cmd, const FrameData &f) {
    { // Sombra do sol: perto na metade esquerda do mapa, longe na direita
      const auto d = deepTarget(sunMap, 1, false);
      auto *pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &d);
      uniforms(cmd, f);
      Shape_ o;
      o.deep = o.write = o.bias = true;
      o.op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
      for (int half_ = 0; half_ < 2; ++half_) {
        const SDL_GPUViewport v{float(half_ * mapSide), 0, mapSide, mapSide, 0, 1};
        const SDL_Rect sc{half_ * mapSide, 0, mapSide, mapSide};
        SDL_SetGPUViewport(pass, &v), SDL_SetGPUScissor(pass, &sc);
        if (!groundKeys.empty()) {
          Shape_ m = o;
          m.mesh = true;
          SDL_BindGPUGraphicsPipeline(pass, pipe("terreno sombra", shader("terreno.vert", 0, 0, 2), shader("nada.frag", 0, 0, 0), m));
          land(cmd, pass, float(half_ + 1), false);
        }
        SDL_BindGPUGraphicsPipeline(pass, pipe("cartao sombra", shader("cartao.vert", 0, 1, 2), shader("cartao_sombra.frag", 3, 1, 1), o));
        figures(cmd, pass, solid, float(half_ + 1), 0);
      }
      SDL_EndGPURenderPass(pass);
    }
    { // Profundidade antes de tudo: evita pintar o que será coberto e alimenta oclusão, água e fumaça
      const auto d = deepTarget(depth, 0, false);
      auto *pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &d);
      uniforms(cmd, f);
      Shape_ o;
      o.deep = o.write = true;
      if (!groundKeys.empty()) {
        Shape_ m = o;
        m.mesh = true;
        SDL_BindGPUGraphicsPipeline(pass, pipe("terreno fundo", shader("terreno.vert", 0, 0, 2), shader("nada.frag", 0, 0, 0), m));
        land(cmd, pass, 0, false);
      }
      SDL_BindGPUGraphicsPipeline(pass, pipe("cartao fundo", shader("cartao.vert", 0, 1, 2), shader("cartao_fundo.frag", 3, 1, 1), o));
      figures(cmd, pass, sorted, 0, 0); // a fumaça fica de fora: ela nunca cobre o que está atrás
      SDL_EndGPURenderPass(pass);
    }
    auto quad = [&](SDL_GPUTexture *to, const char *name, SDL_GPUTextureFormat format, const std::vector<SDL_GPUTextureSamplerBinding> &in,
                    const void *extra = nullptr, Uint32 size = 0, bool blend = false, bool useFrame = true) {
      const auto c = target(to, false, blend);
      auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
      if (useFrame)
        uniforms(cmd, f);
      full(cmd, pass, name, format, in, useFrame, extra, size, blend);
      SDL_EndGPURenderPass(pass);
    };
    quad(linear, "linear", SDL_GPU_TEXTUREFORMAT_R32_FLOAT, {{depth, point}});
    quad(ao, "oclusao", SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, {{linear, point}});
    quad(aoSoft, "suaviza", SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, {{ao, point}, {linear, point}});
    if (set.water) {
      FrameData m = f;
      m.eye.y = 2 * set.level - f.eye.y;
      for (int i = 0; i < 4; ++i) // espelha a altura
        m.vp[size_t(4 + i)] *= -1, m.vpNow[size_t(4 + i)] *= -1, m.vpOld[size_t(4 + i)] *= -1;
      // As matrizes do sol são relativas à câmera de verdade.
      m.sunNear = moved(f.sunNear, {0, m.eye.y - f.eye.y, 0}), m.sunFar = moved(f.sunFar, {0, m.eye.y - f.eye.y, 0});
      m.misc.y = 1;
      scene(cmd, m, true);
    }
    scene(cmd, f, false);
    const auto a = skyOf(set.skyA), b = skyOf(set.skyB.empty() ? set.skyA : set.skyB);
    if (set.dense > 0) {
      quad(clouds, "nuvens", hdr, {{linear, point}, {shape, wrap}, {noise, wrap}, a, b});
      quad(color, "funde", hdr, {{clouds, edge}, {linear, point}}, nullptr, 0, true);
      if (smokeLast()) {
        const SDL_GPUColorTargetInfo c[2]{target(color, false, true), target(motion, false, true)};
        const auto d = deepTarget(depth, 0, true);
        auto *pass = SDL_BeginGPURenderPass(cmd, c, 2, &d);
        uniforms(cmd, f);
        paint(cmd, pass, airy, false);
        SDL_EndGPURenderPass(pass);
      }
    }
  }
  void finish(SDL_GPUCommandBuffer *cmd, const FrameData &f, SDL_GPUTexture *resolved) {
    auto quad = [&](SDL_GPUTexture *to, const char *name, SDL_GPUTextureFormat format, const std::vector<SDL_GPUTextureSamplerBinding> &in,
                    const Vec4 *extra, int n, bool useFrame, bool blend = false) {
      const auto c = target(to, false, blend);
      auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
      if (useFrame)
        uniforms(cmd, f);
      full(cmd, pass, name, format, in, useFrame, extra, Uint32(n) * Uint32(sizeof(Vec4)), blend);
      SDL_EndGPURenderPass(pass);
    };
    quad(tiles, "ladrilho", SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, {{motion, point}}, nullptr, 0, true);
    const Vec4 m{set.shutter * (1.f / 60) / std::max(set.dt, 1e-3f), 34.f * float(h) / 1080, 0, 0};
    quad(sharp, "movimento", hdr, {{resolved, edge}, {motion, point}, {tiles, edge}, {linear, point}}, &m, 1, true);
    for (size_t n = 0; n < bloom.size(); ++n) {
      const Vec4 p{n == 0 ? 1.f : 0.f, 0, 0, 0};
      quad(bloom[n], "desce", hdr, {{n ? bloom[n - 1] : sharp, edge}}, &p, 1, false);
    }
    for (size_t n = bloom.size(); n-- > 1;) {
      const Vec4 p{1, .62f, 0, 0}; // cada nível entra por cima do anterior
      quad(bloom[n - 1], "sobe", hdr, {{bloom[n], edge}}, &p, 1, false, true);
    }
    const Vec4 p[5]{{set.bloom, set.rays, set.grain, set.vignette},
                    {set.saturation, set.contrast, set.sharpen, 0},
                    {set.shadowTint.x, set.shadowTint.y, set.shadowTint.z, 0},
                    {set.lightTint.x, set.lightTint.y, set.lightTint.z, 0},
                    {set.focusNear, set.blur, 0, 0}};
    auto *screen = static_cast<SDL_GPUTexture *>(SDL_GetPointerProperty(SDL_GetTextureProperties(out), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
    check(screen, "a textura de saída do palco não é da placa");
    auto c = target(screen);
    c.cycle = false;
    auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
    uniforms(cmd, f);
    full(cmd, pass, "final", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, {{sharp, edge}, {bloom.empty() ? black : bloom[0], edge}, {linear, edge}}, 1, p, sizeof p);
    SDL_EndGPURenderPass(pass);
  }
  void clean() {
    std::erase_if(lands, [&](auto &e) {
      if (e.second.used + 240 > count)
        return false;
      SDL_ReleaseGPUBuffer(gpu, e.second.vertices), SDL_ReleaseGPUBuffer(gpu, e.second.indices);
      return true;
    });
    std::erase_if(batches, [&](auto &e) { return e.second.used + 240 <= count; });
    for (auto &s : sheets) // um minuto sem aparecer
      if (s.color && s.used + 3600 < count)
        release(s);
  }
};

Stage::Stage(SDL_Renderer *r, fs::path folder) : my(std::make_unique<Impl>(r, std::move(folder))) {}
Stage::~Stage() = default;

void Stage::begin(const Setup &setup, bool live) {
  auto &m = *my;
  m.set = setup;
  m.live = live;
  ++m.count;
  m.cards.clear(), m.cardSheets.clear(), m.groundKeys.clear();
  m.open = nullptr;
}
const Stage::Figure &Stage::figure(const std::string &map, const std::string &id) {
  auto &m = *my;
  auto it = m.maps.find(map);
  if (it == m.maps.end()) {
    const auto file = findAsset(m.assets, map + "_mapa", {".json"});
    check(!file.empty(), "card: falta " + map + "_mapa.json em assets/");
    std::map<std::string, Figure> out;
    const J sheet_ = parse(readFile(file), map + "_mapa.json");
    for (const auto &[key, v] : sheet_.items()) {
      check(v.is_array() && v.size() >= 8, "card: cada figura é [folha,x,y,w,h,âncora x,âncora y,px por unidade,fundo]");
      Figure f;
      f.sheet = m.sheet(v[0]);
      f.x = v[1], f.y = v[2], f.w = v[3], f.h = v[4], f.ax = v[5], f.ay = v[6], f.k = v[7];
      f.deep = v.size() > 8 ? v[8].get<float>() : 0;
      out[key] = f;
    }
    it = m.maps.emplace(map, std::move(out)).first;
  }
  const auto f = it->second.find(id);
  check(f != it->second.end(), "card: não há \"" + id + "\" em " + map + "_mapa.json");
  return f->second;
}
void Stage::card(const Figure &f, Card c) {
  auto &m = *my;
  // Vêm provisoriamente em rect: escala, espelhado e quanto alargar (0 = nada).
  const float s = c.rect.x, flip = c.rect.y, wide = c.rect.z > 0 ? c.rect.z * s : s;
  const float left = flip ? -(f.w - f.ax) : -f.ax;
  c.rect = {left / f.k * wide, -(f.h - f.ay) / f.k * s, f.w / f.k * wide, f.h / f.k * s};
  c.uv = {f.x, f.y, f.x + f.w, f.y + f.h};
  if (flip)
    std::swap(c.uv.x, c.uv.z);
  c.kind.y = f.deep * s;
  auto &cards = m.open ? m.open->cards : m.cards;
  auto &sheets = m.open ? m.open->sheets : m.cardSheets;
  cards.push_back(c), sheets.push_back(f.sheet);
}
void Stage::plain(const Card &c) {
  auto &m = *my;
  (m.open ? m.open->cards : m.cards).push_back(c);
  (m.open ? m.open->sheets : m.cardSheets).push_back(-1);
}
bool Stage::hasBatch(const std::string &key) {
  const auto it = my->batches.find(key);
  if (it == my->batches.end())
    return false;
  it->second.used = my->count;
  return true;
}
void Stage::openBatch(const std::string &key) {
  check(!my->open, "static não funciona dentro de outro static");
  my->open = &my->batches[key];
  my->open->used = my->count;
}
void Stage::closeBatch() { my->open = nullptr; }
void Stage::preload(const std::string &name, bool ground) {
  if (ground)
    my->askLayer(name);
  else if (!my->askSky(name))
    my->ready(my->sheet(name));
}
void Stage::ground(const std::string &key, const std::function<Ground()> &make) {
  auto &m = *my;
  auto it = m.lands.find(key);
  if (it == m.lands.end()) {
    const auto g = make();
    const int cols = int(g.x.size()), rows_ = int(g.z.size());
    check(cols >= 4 && rows_ >= 4 && int(g.h.size()) == cols * rows_, "terrain: h tem um valor por ponto da grade, coluna por coluna, com uma fileira extra em cada lado");
    check(g.weight.size() == g.layers.size() && !g.layers.empty() && g.layers.size() <= 8, "terrain: de 1 a 8 camadas, com um peso cada");
    for (const auto &q : g.weight)
      check(q.size() == g.h.size(), "terrain: cada peso tem um valor por ponto");
    std::vector<Vertex> v;
    std::vector<Uint16> index;
    auto at = [&](int c, int r) { return g.h[size_t(c * rows_ + r)]; };
    for (int c = 1; c + 1 < cols; ++c)
      for (int r = 1; r + 1 < rows_; ++r) {
        const Vec3 n = unit({-(at(c + 1, r) - at(c - 1, r)) / (g.x[size_t(c + 1)] - g.x[size_t(c - 1)]), 1,
                             -(at(c, r + 1) - at(c, r - 1)) / (g.z[size_t(r + 1)] - g.z[size_t(r - 1)])});
        Vertex p{g.x[size_t(c)], at(c, r), g.z[size_t(r)], {Sint8(n.x * 127), Sint8(n.y * 127), Sint8(n.z * 127), 0}, {}, {}};
        for (size_t l = 0; l < g.weight.size(); ++l)
          (l < 4 ? p.w0[l] : p.w1[l - 4]) = Uint8(std::lround(std::clamp(g.weight[l][size_t(c * rows_ + r)], 0.f, 1.f) * 255));
        v.push_back(p);
      }
    check(v.size() < 65535, "terrain: grade grande demais (até 65 mil pontos)");
    const int inner = rows_ - 2;
    for (int c = 0; c + 3 < cols; ++c)
      for (int r = 0; r + 1 < inner; ++r) {
        const Uint16 a = Uint16(c * inner + r), b = Uint16(a + 1), d = Uint16(a + inner), e = Uint16(d + 1);
        index.insert(index.end(), {a, b, e, a, e, d});
      }
    Impl::Land l;
    for (size_t i = 0; i < g.layers.size(); ++i)
      l.layers[i] = float(m.layer(g.layers[i])), l.size[i] = i < g.size.size() ? g.size[i] : 8;
    l.vertices = m.buffer(v.data(), Uint32(v.size() * sizeof(Vertex)), SDL_GPU_BUFFERUSAGE_VERTEX);
    l.indices = m.buffer(index.data(), Uint32(index.size() * 2), SDL_GPU_BUFFERUSAGE_INDEX);
    l.count = Uint32(index.size());
    it = m.lands.emplace(key, l).first;
  }
  it->second.used = m.count;
  m.groundKeys.push_back(key);
}
void Stage::chunk(const std::string &name) {
  auto &m = *my;
  if (m.lands.contains(name) && m.batches.contains(name)) {
    ground(name, [] { return Ground{}; });
    hasBatch(name);
    return;
  }
  const auto file = findAsset(m.assets, name, {".bloco"});
  check(!file.empty(), "bloco não encontrado em assets/: " + name + ".bloco");
  const auto data = readFile(file);
  size_t at = 0;
  auto bytes = [&](void *to, size_t n) {
    check(at + n <= data.size(), "bloco cortado: " + name);
    std::memcpy(to, data.data() + at, n);
    at += n;
  };
  auto number = [&] {
    Uint32 v = 0;
    bytes(&v, 4);
    return v;
  };
  auto word = [&] {
    std::string s(std::min<size_t>(number(), 200), ' ');
    bytes(s.data(), s.size());
    return s;
  };
  char mark[8];
  bytes(mark, 8);
  check(!std::memcmp(mark, "PALCO1", 6), "não é um bloco do palco: " + name);
  const Uint32 cols = number(), rows_ = number(), layers = number();
  check(cols <= 4096 && rows_ <= 4096 && layers >= 1 && layers <= 8, "bloco com medidas inválidas: " + name);
  Ground g;
  for (Uint32 i = 0; i < layers; ++i) {
    float size;
    bytes(&size, 4);
    g.size.push_back(size);
    g.layers.push_back(word());
  }
  const size_t n = size_t(cols) * rows_;
  g.x.resize(cols), g.z.resize(rows_), g.h.resize(n);
  bytes(g.x.data(), cols * 4), bytes(g.z.data(), rows_ * 4), bytes(g.h.data(), n * 4);
  std::vector<Uint8> w(n);
  for (Uint32 i = 0; i < layers; ++i) {
    bytes(w.data(), n);
    auto &to = g.weight.emplace_back(n);
    for (size_t k = 0; k < n; ++k)
      to[k] = float(w[k]) / 255;
  }
  ground(name, [&] { return g; });
  std::vector<const Figure *> figures;
  for (Uint32 i = 0, count = number(); i < count && i < 65536; ++i) { // "mapa:figura"
    const auto id = word();
    const auto cut = id.find(':');
    check(cut != std::string::npos, "bloco " + name + ": figura sem mapa: " + id);
    figures.push_back(&figure(id.substr(0, cut), id.substr(cut + 1)));
  }
  openBatch(name);
  for (Uint32 i = 0, count = number(); i < count; ++i) {
    struct {
      Uint16 id;
      Uint8 flip, shape; // shape: largura nos 4 bits de cima, inclinação nos de baixo; 0 é a figura como ela é
      float x, y, z, scale, wind, r, g, b, through;
    } c;
    bytes(&c, sizeof c);
    check(c.id < figures.size(), "bloco " + name + ": figura fora da lista");
    Card k{};
    k.at = {c.x, c.y, c.z, c.shape ? float(c.shape % 16 - 8) * .011f : 0};
    k.rect = {c.scale, float(c.flip), c.shape ? 1 + float(c.shape / 16 - 8) * .045f : 0, 0};
    k.tint = {c.r, c.g, c.b, 1};
    k.kind = {c.wind, 0, 0, 0};
    k.stripe.w = c.through;
    card(*figures[c.id], k);
  }
  closeBatch();
}
// Formato, sem espaços: "MALHA1\0\0", camadas, pontos e índices (u32); por camada, tamanho (f32) e nome (u32 e bytes);
// por ponto, x y z (f32), normal e luz do ambiente (4 × i8) e pesos das 8 camadas (u8); por fim, os índices (u32), três por triângulo.
void Stage::solid(const std::string &name) {
  auto &m = *my;
  auto it = m.lands.find(name);
  if (it == m.lands.end()) {
    const auto file = findAsset(m.assets, name, {".malha"});
    check(!file.empty(), "malha não encontrada em assets/: " + name + ".malha");
    const auto data = readFile(file);
    size_t at = 0;
    auto bytes = [&](void *to, size_t n) {
      check(at + n <= data.size(), "malha cortada: " + name);
      std::memcpy(to, data.data() + at, n);
      at += n;
    };
    char mark[8];
    Uint32 head[3];
    bytes(mark, 8), bytes(head, sizeof head);
    check(!std::memcmp(mark, "MALHA1", 6), "não é uma malha do palco: " + name);
    check(head[0] >= 1 && head[0] <= 8 && head[1] >= 3 && head[1] < 1u << 22 && head[2] >= 3 && head[2] % 3 == 0 && head[2] < 1u << 25, "malha com medidas inválidas: " + name);
    Impl::Land l;
    for (Uint32 i = 0; i < head[0]; ++i) {
      Uint32 n = 0;
      bytes(&l.size[i], 4), bytes(&n, 4);
      std::string layer(std::min<size_t>(n, 200), ' ');
      bytes(layer.data(), layer.size());
      l.layers[i] = float(m.layer(layer));
    }
    std::vector<Vertex> v(head[1]);
    std::vector<Uint32> index(head[2]);
    bytes(v.data(), v.size() * sizeof(Vertex)), bytes(index.data(), index.size() * 4);
    for (const auto i : index)
      check(i < head[1], "malha " + name + ": índice fora da lista de pontos");
    l.vertices = m.buffer(v.data(), Uint32(v.size() * sizeof(Vertex)), SDL_GPU_BUFFERUSAGE_VERTEX);
    l.indices = m.buffer(index.data(), Uint32(index.size() * 4), SDL_GPU_BUFFERUSAGE_INDEX);
    l.count = head[2], l.wide = true;
    it = m.lands.emplace(name, l).first;
  }
  it->second.used = m.count;
  m.groundKeys.push_back(name);
}
SDL_Texture *Stage::finish(int w, int h) {
  auto &m = *my;
  m.targets(w, h, std::clamp(m.set.quality, .4f, 1.f));
  m.prepare();
  drawn = m.drawnCards;
  auto halton = [](int i, int base) {
    float f = 1, r = 0;
    for (; i > 0; i /= base)
      f /= float(base), r += f * float(i % base);
    return r;
  };
  const int samples = m.live ? 1 : 16;
  for (int n = 0; n < samples; ++n) {
    const int index = m.live ? int(m.count % 1024) : n;
    const float jx = halton(index % 16 + 1, 2) - .5f, jy = halton(index % 16 + 1, 3) - .5f;
    auto f = m.frame(jx, jy, index);
    auto *cmd = SDL_AcquireGPUCommandBuffer(m.gpu);
    check(cmd, SDL_GetError());
    m.render(cmd, f);
    const int now = m.turn ^ 1;
    const Vec4 p{m.live ? (m.fresh ? 1.f : .09f) : 1 / float(n + 1), m.live ? 0.f : 1.f, 0, 0};
    const auto c = Impl::target(m.history[now]);
    auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
    m.uniforms(cmd, f);
    m.full(cmd, pass, "temporal", hdr, {{m.color, m.point}, {m.history[m.turn], m.edge}, {m.motion, m.point}, {m.linear, m.point}}, 1, &p, sizeof p);
    SDL_EndGPURenderPass(pass);
    m.turn = now;
    if (n + 1 == samples) {
      m.lastVp = f.vpNow, m.lastEye = m.set.eye;
      m.finish(cmd, f, m.history[now]);
    }
    check(SDL_SubmitGPUCommandBuffer(cmd), SDL_GetError());
  }
  m.fresh = false;
  m.clean();
  return m.out;
}
} // namespace adam
