#include "palco.hpp"
#include "core/json.hpp"
#include "shaders.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <numbers>
#include <set>
#include <thread>

namespace adam {
namespace {
constexpr float pi = std::numbers::pi_v<float>;
constexpr int envW = 512, envH = 256, envLevels = 7, layerSide = 1024, maxLayers = 32;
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
      waterClear, cloud, cloudColor, bounce, detail, misc, sight, sh[9];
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
  int full = 0;   // largura original, quando comprimida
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
// skip: quantos níveis, dos maiores, deixar de fora para poupar memória da placa.
Pixels packedPixels(const fs::path &file, int skip = 0) {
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
// Acha e lê a imagem. O PNG, quando existe, vale mais que a versão comprimida.
fs::path findPixels(const fs::path &assets, const std::string &name) { return findAsset(assets, name, {".png", ".jpg", ".bc7"}); }
Pixels anyPixels(const fs::path &file, bool color, int skip = 0) {
  return file.empty() ? Pixels{} : file.extension() == ".bc7" ? packedPixels(file, skip) : color ? colorPixels(file) : plainPixels(file);
}
} // namespace

struct Stage::Impl {
  SDL_Renderer *r;
  SDL_GPUDevice *gpu;
  fs::path assets;
  Setup set;
  Detail much;
  int mapSide = 0; // lado de cada metade do mapa de sombra
  bool live = false;

  struct Sheet {
    std::string name;
    SDL_GPUTexture *color = nullptr, *normal = nullptr, *mat = nullptr;
    std::future<std::array<Pixels, 3>> coming;
    std::array<Pixels, 3> got; // lidas, à espera de subir
    int up = 0;                // quantas das três já foram tratadas
    float w = 1, h = 1;
    float shrunk = 1; // tamanho na placa em relação ao original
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
    bool rock = false; // malha, que pode se abrir na frente de quem a câmera segue
    bool kept = false; // veio de um arquivo: demora mais a sair da placa
    unsigned long used = 0;
  };
  // Chão pronto para subir: tudo o que dá para fazer fora do quadro.
  struct Mesh {
    std::vector<Vertex> v;
    std::vector<Uint16> narrow;
    std::vector<Uint32> wide;
    std::vector<std::string> layers;
    std::vector<float> size;
  };
  struct Planted { // uma figura de um bloco, como está no arquivo
    Uint16 id;
    Uint8 flip, shape; // shape: largura nos 4 bits de cima, inclinação nos de baixo; 0 é a figura como ela é
    float x, y, z, scale, wind, r, g, b, through;
  };
  struct Block {
    Mesh mesh;
    std::vector<std::string> ids; // "mapa:figura"
    std::vector<Planted> plants;
  };
  // O que a escolha de cada quadro precisa saber de uma figura, junto na memória.
  struct Brief {
    float x, y, z, reach;
    int sheet;
    float soft; // kind.w
  };
  static Brief brief(const Card &c, int sheet) {
    const auto &q = c.rect;
    const float reach = c.kind.w > 1.5f ? 1e4f : std::hypot(std::max(std::abs(q.x), std::abs(q.x + q.z)), std::max(std::abs(q.y), std::abs(q.y + q.w)));
    return {c.at.x, c.at.y, c.at.z, reach, sheet, c.kind.w};
  }
  struct Batch {
    std::vector<Card> cards;
    std::vector<int> sheets;
    std::vector<Brief> briefs;
    bool wild = false; // planta de um bloco: a vegetação rala deixa parte das pequenas de fora
    int slot = -1; // onde começa no acervo da placa; −1: não coube e vai a cada quadro
    unsigned long used = 0;
  };
  // Acervo: as figuras dos lotes ficam na placa enquanto o lote existir. Cada quadro manda só os números delas.
  static constexpr Uint32 stock = 1 << 16;
  std::map<Uint32, Uint32> taken; // começo → quantas
  SDL_GPUBuffer *stockBuffer = nullptr;
  void store(Batch &b) {
    const Uint32 n = Uint32(b.cards.size());
    b.briefs.clear();
    for (size_t i = 0; i < b.cards.size(); ++i)
      b.briefs.push_back(brief(b.cards[i], b.sheets[i]));
    b.slot = -1;
    if (!n)
      return;
    Uint32 at = 0;
    for (const auto &[start, many] : taken) {
      if (start - at >= n)
        break;
      at = start + many;
    }
    if (at + n > stock)
      return;
    if (!stockBuffer) {
      const SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, stock * Uint32(sizeof(Card)), 0};
      stockBuffer = SDL_CreateGPUBuffer(gpu, &info);
      check(stockBuffer, SDL_GetError());
    }
    send(stockBuffer, at * Uint32(sizeof(Card)), b.cards.data(), n * Uint32(sizeof(Card)));
    taken[at] = n, b.slot = int(at);
  }
  std::vector<Sheet> sheets;
  std::map<std::string, int> sheetOf;
  std::map<std::string, std::map<std::string, Figure>> maps;
  std::map<std::string, Sky> skies;
  std::map<std::string, std::future<SkyData>> skyComing;
  std::map<std::string, std::future<std::array<Pixels, 2>>> layerComing;
  std::map<std::string, std::future<Block>> blockComing;
  std::map<std::string, std::future<Mesh>> solidComing;
  std::set<std::string> absent; // blocos vizinhos que não existem
  size_t room = 0;              // quanto ainda pode subir para a placa neste quadro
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
  SDL_GPUTexture *flatNormal = nullptr, *flatMat = nullptr, *black = nullptr, *noise = nullptr, *shape = nullptr, *areaMap = nullptr, *searchMap = nullptr;
  SDL_GPUTexture *groundColor = nullptr, *groundRelief = nullptr, *sunMap = nullptr;
  bool groundPacked = false;
  // Refeito a cada quadro: as figuras avulsas e a lista de quais desenhar, em ordem.
  struct Flow {
    SDL_GPUBuffer *buffer = nullptr;
    SDL_GPUTransferBuffer *transfer = nullptr;
    Uint32 room = 0;
  } cardFlow, orderFlow;

  // Alvos do tamanho da tela
  int w = 0, h = 0, outW = 0, outH = 0;
  SDL_GPUTexture *depth = nullptr, *linear = nullptr, *ao = nullptr, *aoSoft = nullptr, *mirror = nullptr, *mirrorDepth = nullptr,
                 *color = nullptr, *motion = nullptr, *clouds = nullptr, *history[2]{}, *tiles = nullptr, *sharp = nullptr,
                 *flat = nullptr, *smooth = nullptr, *edges = nullptr, *weights = nullptr; // só quando a suavização escolhida usa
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
    shadowSize();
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
    for (auto *t : {flatNormal, flatMat, black, noise, shape, areaMap, searchMap, groundColor, groundRelief, sunMap})
      SDL_ReleaseGPUTexture(gpu, t);
    for (auto *s : {wrap, edge, point, compare, around})
      SDL_ReleaseGPUSampler(gpu, s);
    for (auto &[_, p] : pipes)
      SDL_ReleaseGPUGraphicsPipeline(gpu, p);
    for (auto &[_, s] : shaders)
      SDL_ReleaseGPUShader(gpu, s);
    for (auto *f : {&cardFlow, &orderFlow})
      SDL_ReleaseGPUBuffer(gpu, f->buffer), SDL_ReleaseGPUTransferBuffer(gpu, f->transfer);
    SDL_ReleaseGPUBuffer(gpu, stockBuffer);
  }

  void shadowSize() {
    const int side = much.shadows >= 3 ? 4096 : much.shadows == 2 ? 2048 : much.shadows == 1 ? 1024 : 16;
    if (side == mapSide)
      return;
    SDL_ReleaseGPUTexture(gpu, sunMap);
    mapSide = side;
    sunMap = texture(depthFormat, side * 2, side, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
  }
  void choose(const Detail &d) {
    const bool sheets_ = d.textures != much.textures, sizes = d.clouds != much.clouds || d.water != much.water || d.aa != much.aa;
    much = d;
    shadowSize();
    if (sheets_)
      for (auto &s : sheets) // voltam do disco no tamanho novo
        release(s);
    if (sizes)
      dropTargets();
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
  // Copia para a memória de envio; sem memória, avisa em vez de escrever no vazio.
  void copy(SDL_GPUTransferBuffer *b, const void *data, size_t size, bool cycle = false) {
    check(b, SDL_GetError());
    auto *to = SDL_MapGPUTransferBuffer(gpu, b, cycle);
    check(to, std::string("a placa de vídeo ficou sem memória: ") + SDL_GetError());
    std::memcpy(to, data, size);
    SDL_UnmapGPUTransferBuffer(gpu, b);
  }
  void upload(SDL_GPUTexture *t, const void *data, int pixel, int tw, int th, int layer = 0, bool mips = false, int deep = 1) {
    SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(tw * th * deep * pixel), 0};
    auto *b = SDL_CreateGPUTransferBuffer(gpu, &info);
    copy(b, data, info.size);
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
    send(b, 0, data, size);
    return b;
  }
  void send(SDL_GPUBuffer *b, Uint32 where, const void *data, Uint32 size) {
    const SDL_GPUTransferBufferCreateInfo up{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
    auto *t = SDL_CreateGPUTransferBuffer(gpu, &up);
    copy(t, data, size);
    auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
    auto *pass = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTransferBufferLocation from{t, 0};
    const SDL_GPUBufferRegion to{b, where, size};
    SDL_UploadToGPUBuffer(pass, &from, &to, false);
    SDL_EndGPUCopyPass(pass);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(gpu, t);
  }
  void flow(SDL_GPUCopyPass *pass, Flow &f, const void *data, Uint32 size) {
    if (std::max(size, 64u) > f.room) {
      SDL_ReleaseGPUBuffer(gpu, f.buffer), SDL_ReleaseGPUTransferBuffer(gpu, f.transfer);
      f.room = std::max(size * 2, 4096u);
      const SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, f.room, 0};
      const SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, f.room, 0};
      f.buffer = SDL_CreateGPUBuffer(gpu, &b), f.transfer = SDL_CreateGPUTransferBuffer(gpu, &t);
      check(f.buffer && f.transfer, SDL_GetError());
    }
    if (!size)
      return;
    copy(f.transfer, data, size, true);
    const SDL_GPUTransferBufferLocation from{f.transfer, 0};
    const SDL_GPUBufferRegion to{f.buffer, 0, size};
    SDL_UploadToGPUBuffer(pass, &from, &to, true);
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
    areaMap = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, 160, 560, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    upload(areaMap, smaaTables, 2, 160, 560);
    searchMap = texture(SDL_GPU_TEXTUREFORMAT_R8_UNORM, 64, 16, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    upload(searchMap, smaaTables + 160 * 560 * 2, 1, 64, 16);
  }
  void release(Sheet &s) {
    if (s.coming.valid())
      s.coming.wait();
    for (auto **t : {&s.color, &s.normal, &s.mat})
      SDL_ReleaseGPUTexture(gpu, *t), *t = nullptr;
    s.asked = false, s.up = 0, s.got = {};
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
    copy(b, p.data.data(), p.data.size());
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
    if (s.up == 3)
      return true;
    if (!s.asked) {
      const auto stem = s.name.substr(0, s.name.rfind('.'));
      const auto file = findPixels(assets, s.name);
      check(!file.empty(), "imagem não encontrada em assets/: " + s.name);
      const auto n = findPixels(assets, stem + "_n"), m = findPixels(assets, stem + "_m");
      const int skip = 2 - much.textures;
      s.coming = std::async(std::launch::async, [=] {
        std::array<Pixels, 3> p;
        auto b = std::async(std::launch::async, [&] { return anyPixels(n, false, skip); });
        auto c = std::async(std::launch::async, [&] { return anyPixels(m, false, skip); });
        p[0] = anyPixels(file, true, skip);
        p[1] = b.get(), p[2] = c.get();
        return p;
      });
      s.asked = true;
    }
    if (s.coming.valid()) {
      if (live && s.coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
      s.got = s.coming.get();
      s.w = float(s.got[0].w), s.h = float(s.got[0].h);
      s.shrunk = s.got[0].packed ? float(s.got[0].w) / float(s.got[0].full) : 1;
    }
    // Várias folhas grandes no mesmo quadro travariam o voo: na janela sobem em doses.
    for (; s.up < 3; ++s.up) {
      auto &p = s.got[size_t(s.up)];
      if (live && !room)
        return false;
      room -= std::min(room, p.data.size());
      (s.up == 0 ? s.color : s.up == 1 ? s.normal : s.mat) = image(p, s.up == 0);
      p = {};
    }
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
    bool deep = false, write = false, blend = false, mesh = false, bias = false;
    SDL_GPUCompareOp op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
  };
  struct Part {
    std::string name;
    int samplers = 0, buffers = 0, uniforms = 0;
  };
  struct Recipe {
    Part vert, frag;
    Shape_ shape;
  };
  // Tudo o que o palco usa está nesta lista: warm() monta todos ao abrir, e nada fica para o meio do jogo.
  static const std::map<std::string, Recipe> &recipes() {
    static const auto all = [] {
      const Part sheet{"cartao.vert", 0, 3, 2}, grid{"terreno.vert", 0, 0, 2}, screen{"tela.vert"};
      const Part figure{"cartao.frag", 9, 2, 1}, soil{"terreno.frag", 7, 0, 2}, sky{"ceu.frag", 5, 0, 2}, none{"nada.frag"}, ajar{"aberto.frag", 0, 0, 1};
      Shape_ scene{{hdr, hdr}, true}, mirror{{hdr}, true}, deep{{}, true, true};
      auto with = [](Shape_ s, auto change) { return change(s), s; };
      auto mesh = [](Shape_ &s) { s.mesh = s.write = true; };
      const auto sun = with(deep, [](Shape_ &s) { s.bias = true, s.op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL; });
      std::map<std::string, Recipe> m{
          {"cartao", {sheet, figure, with(scene, [](Shape_ &s) { s.blend = true; })}},
          {"cartaor", {sheet, figure, with(mirror, [](Shape_ &s) { s.blend = s.write = true; })}},
          {"ceu", {screen, sky, scene}},
          {"ceur", {screen, sky, mirror}},
          {"terreno", {grid, soil, with(scene, mesh)}},
          {"terrenor", {grid, soil, with(mirror, mesh)}},
          {"agua", {{"agua.vert", 0, 0, 2}, {"agua.frag", 6, 0, 1}, with(scene, [](Shape_ &s) { s.blend = s.write = true; })}},
          {"terreno sombra", {grid, none, with(sun, mesh)}},
          {"cartao sombra", {sheet, {"cartao_sombra.frag", 3, 2, 1}, sun}},
          {"terreno fundo", {grid, none, with(deep, mesh)}},
          {"terreno aberto", {grid, ajar, with(deep, mesh)}},
          {"cartao fundo", {sheet, {"cartao_fundo.frag", 3, 2, 1}, deep}}};
      auto full = [&](const char *name, SDL_GPUTextureFormat to, int samplers, int uniforms, bool blend = false) {
        m[name] = {screen, {std::string(name) + ".frag", samplers, 0, uniforms}, {{to}, false, false, blend}};
      };
      full("filtra", hdr, 1, 1), full("linear", SDL_GPU_TEXTUREFORMAT_R32_FLOAT, 1, 1);
      full("oclusao", SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, 1, 1), full("suaviza", SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, 2, 1);
      full("nuvens", hdr, 5, 1), full("funde", hdr, 2, 1, true), full("temporal", hdr, 4, 2);
      full("aperta", hdr, 1, 0), full("rapida", hdr, 1, 1), full("borda", SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, 1, 1);
      full("peso", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 3, 1), full("mescla", hdr, 2, 1);
      full("ladrilho", SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, 1, 1), full("movimento", hdr, 4, 2);
      full("desce", hdr, 1, 1), full("sobe", hdr, 1, 1, true), full("final", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 3, 2);
      return m;
    }();
    return all;
  }
  SDL_GPUGraphicsPipeline *pipe(const std::string &key) {
    if (const auto it = pipes.find(key); it != pipes.end())
      return it->second;
    const auto &how = recipes().at(key);
    for (const auto *p : {&how.vert, &how.frag})
      shader(p->name, p->samplers, p->buffers, p->uniforms);
    return pipes[key] = build(key, how);
  }
  // O driver só compila de verdade ao montar o pipeline. Feito no primeiro uso, trava o voo por um instante.
  void warm(const std::function<void(float)> &progress) {
    std::vector<const std::pair<const std::string, Recipe> *> left;
    for (const auto &r_ : recipes())
      if (!pipes.contains(r_.first)) {
        left.push_back(&r_);
        for (const auto *p : {&r_.second.vert, &r_.second.frag})
          shader(p->name, p->samplers, p->buffers, p->uniforms);
      }
    std::atomic<size_t> next = 0, done = 0;
    std::mutex lock;
    std::string wrong;
    const size_t many = std::min(left.size(), size_t(std::clamp(int(std::thread::hardware_concurrency()) - 1, 1, 8)));
    std::vector<std::jthread> crew;
    for (size_t n = 0; n < many; ++n)
      crew.emplace_back([&] {
        for (size_t i; (i = next++) < left.size(); ++done)
          try {
            auto *made = build(left[i]->first, left[i]->second);
            const std::lock_guard hold(lock);
            pipes[left[i]->first] = made;
          } catch (const std::exception &e) {
            const std::lock_guard hold(lock);
            wrong = e.what();
          }
      });
    while (done < left.size()) {
      if (progress)
        progress(float(done) / float(left.size()));
      SDL_Delay(4);
    }
    crew.clear();
    check(wrong.empty(), wrong);
  }
  SDL_GPUGraphicsPipeline *build(const std::string &key, const Recipe &how) const {
    const auto &o = how.shape;
    SDL_GPUGraphicsPipelineCreateInfo i{};
    i.vertex_shader = shaders.at(how.vert.name), i.fragment_shader = shaders.at(how.frag.name);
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
    return p;
  }
  // Passada de tela cheia. frame: 1 quando o shader usa o bloco Frame.
  void full(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::string &name,
            const std::vector<SDL_GPUTextureSamplerBinding> &in, int frame, const void *extra, Uint32 size) {
    SDL_BindGPUGraphicsPipeline(pass, pipe(name));
    if (!in.empty())
      SDL_BindGPUFragmentSamplers(pass, 0, in.data(), Uint32(in.size()));
    if (size)
      SDL_PushGPUFragmentUniformData(cmd, Uint32(frame), extra, size);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
  }

  // --- Alvos
  void dropTargets() {
    for (auto **t : {&depth, &linear, &ao, &aoSoft, &mirror, &mirrorDepth, &color, &motion, &clouds, &history[0], &history[1], &tiles, &sharp, &flat, &smooth, &edges, &weights})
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
    const int m = much.water >= 2 ? 2 : 4, c = much.clouds >= 2 ? 2 : 4; // reflexo e nuvens em fração da cena
    mirror = texture(hdr, w / m, h / m, use), mirrorDepth = texture(depthFormat, w / m, h / m, deep);
    color = texture(hdr, w, h, use), motion = texture(hdr, w, h, use);
    clouds = texture(hdr, w / c, h / c, use);
    history[0] = texture(hdr, w, h, use), history[1] = texture(hdr, w, h, use);
    tiles = texture(SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, std::max(1, w / 20), std::max(1, h / 20), use);
    sharp = texture(hdr, w, h, use);
    if (much.aa == 1 || much.aa == 2 || much.aa == 4)
      flat = texture(hdr, w, h, use);
    if (much.aa == 2 || much.aa == 4)
      smooth = texture(hdr, w, h, use), edges = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, w, h, use), weights = texture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, w, h, use);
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
    const float texel = 2 * size / float(mapSide);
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
    f.wind = {s.wind.x, s.wind.y, s.wind.z, s.farAt};
    f.water = {s.level, s.waves, s.foam, s.water ? 1.f : 0.f};
    f.waterDeep = {s.deep.x, s.deep.y, s.deep.z, s.ripple};
    f.waterClear = {s.clear.x, s.clear.y, s.clear.z, 0};
    f.cloud = {s.cloudBase, s.cloudTop, s.cover, s.dense};
    f.cloudColor = {s.cloudTint.x, s.cloudTint.y, s.cloudTint.z, s.cloudSize};
    f.bounce = {s.bounce.x, s.bounce.y, s.bounce.z, s.wet};
    constexpr float taps[]{0, 4, 8, 12}, puffs[]{28, 28, 48, 80, 128}, twist[]{14, 14, 20, 28, 36};
    f.detail = {float(mapSide), taps[much.shadows], puffs[much.clouds], twist[much.clouds]};
    f.misc = {float(index), 0, s.exposure, s.sunDisc};
    f.sight = {s.sight.x - s.eye.x, s.sight.y - s.eye.y, s.sight.z - s.eye.z, s.sightWide};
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
  // sorted e airy (fumaça e riscos próximos), na ordem de mistura. As outras não misturam nada, então vão
  // agrupadas por folha: first, a profundidade; solid, as que jogam sombra no mapa de perto e no de longe.
  std::vector<Run> sorted, airy, first, solid[2];
  struct Item {
    float d;
    Uint32 id; // no acervo ou, de `stock` em diante, entre as avulsas
    int s;
  };
  std::vector<Item> seen, smoke, plain, spare, casts[2]; // casts: também o que está fora da tela e pode jogar sombra
  std::vector<std::pair<Uint64, Uint32>> keys, keysTo;
  std::vector<Card> loose;
  std::vector<Uint32> order;
  std::vector<signed char> open_; // por folha, neste quadro: 0 não perguntou, 1 pronta, −1 a caminho
  // Junta por folha sem mudar a ordem dentro dela.
  void gather(std::vector<Item> &v) {
    std::vector<Uint32> start(sheets.size() + 1);
    for (const auto &i : v)
      ++start[size_t(i.s) + 1];
    for (size_t n = 1; n < start.size(); ++n)
      start[n] += start[n - 1];
    spare.resize(v.size());
    for (const auto &i : v)
      spare[start[size_t(i.s)]++] = i;
    v.swap(spare);
  }
  // Ordena por chaves de 64 bits, 11 por vez.
  void rank() {
    keysTo.resize(keys.size());
    for (int shift = 0; shift < 64; shift += 11) {
      std::array<Uint32, 2049> start{};
      for (const auto &k : keys)
        ++start[size_t((k.first >> shift) & 2047) + 1];
      for (size_t n = 1; n < start.size(); ++n)
        start[n] += start[n - 1];
      for (const auto &k : keys)
        keysTo[start[size_t((k.first >> shift) & 2047)]++] = k;
      keys.swap(keysTo);
    }
  }
  void prepare() {
    const Vec3 right{std::cos(set.yaw), 0, std::sin(set.yaw)}, ahead{std::sin(set.yaw), 0, -std::cos(set.yaw)};
    for (auto *v : {&seen, &smoke, &casts[0], &casts[1]})
      v->clear();
    open_.assign(sheets.size(), 0);
    const float fx = set.focal / halfW();
    const std::pair<Mat4, float> suns[2]{{sunMatrix(set.shadowNear, set.shadowAt), set.shadowNear}, {sunMatrix(set.shadowFar, set.shadowFar * .8f), set.shadowFar}};
    auto place = [&](const Brief &c, Uint32 id) {
      const Vec3 p{c.x - set.eye.x, c.y - set.eye.y, c.z - set.eye.z};
      const float d = p.x * ahead.x + p.z * ahead.z, x = p.x * right.x + p.z * right.z;
      if (d < -c.reach || d > 9000)
        return;
      const bool visible = d > near_ && std::abs(x) * fx < d * 1.03f + c.reach * fx;
      const bool shades = much.shadows > 0 && c.sheet >= 0 && c.soft == 0 && d < set.shadowFar * 2 && std::abs(x) < set.shadowFar * 1.6f;
      if (!visible && !shades)
        return;
      if (c.sheet >= 0) {
        auto &known = open_[size_t(c.sheet)];
        if (!known)
          known = ready(c.sheet) ? 1 : -1;
        if (known < 0)
          return;
      }
      if (visible)
        (c.soft > .3f && d < 400 ? smoke : seen).push_back({d, id, c.sheet});
      if (shades)
        for (int n = 0; n < 2; ++n) { // só entra no mapa que alcança; a folga cobre o balanço do vento
          const auto &[m, size] = suns[n];
          const float edge = 1 + (c.reach * 1.5f + 1) / size;
          if (std::abs(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) < edge && std::abs(m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) < edge)
            casts[n].push_back({d, id, c.sheet});
        }
    };
    const Uint32 rare = much.foliage >= 2 ? ~0u : much.foliage == 1 ? ~0u / 10 * 6 : ~0u / 10 * 3;
    loose = cards;
    for (size_t i = 0; i < cards.size(); ++i)
      place(brief(cards[i], cardSheets[i]), stock + Uint32(i));
    for (auto &[_, b] : batches)
      if (b.used == count) {
        Uint32 at = Uint32(b.slot);
        if (b.slot < 0)
          at = stock + Uint32(loose.size()), loose.insert(loose.end(), b.cards.begin(), b.cards.end());
        for (size_t i = 0; i < b.briefs.size(); ++i)
          if (!b.wild || b.briefs[i].reach > 2.6f || Uint32(i) * 2654435761u < rare)
            place(b.briefs[i], at + Uint32(i));
      }
    std::stable_sort(smoke.begin(), smoke.end(), [](const Item &a, const Item &b) { return a.d > b.d; });
    plain.clear();
    for (const auto &i : seen)
      if (i.s >= 0)
        plain.push_back(i);
    gather(plain), gather(casts[0]), gather(casts[1]);
    // A profundidade já foi resolvida antes, pixel a pixel; a ordem só decide as bordas macias. Longe, o que
    // está quase à mesma distância vai junto por folha, em faixas presas ao mundo: milhares de trocas a menos.
    const float base = dot(set.eye, ahead);
    keys.clear();
    for (size_t i = 0; i < seen.size(); ++i) {
      const float d = seen[i].d, wide = d < 300 ? 3.f : 12.f;
      const float band = d < 60 || seen[i].s < 0 ? d : std::clamp((std::floor((d + base) / wide) + .5f) * wide - base, 0.f, 9100.f);
      auto far = [](float v) { return Uint64((9200 - v) * 4096); }; // de trás para a frente, em 26 bits
      keys.emplace_back(far(band) << 38 | Uint64((seen[i].s + 1) & 4095) << 26 | far(d), Uint32(i));
    }
    rank();
    spare.clear();
    for (const auto &k : keys)
      spare.push_back(seen[k.second]);
    seen.swap(spare);
    order.clear();
    auto runs = [&](const std::vector<Item> &from, std::vector<Run> &to) {
      to.clear();
      for (const auto &i : from) {
        if (to.empty() || to.back().sheet != i.s)
          to.push_back({i.s, Uint32(order.size()), 0});
        order.push_back(i.id);
        ++to.back().count;
      }
    };
    runs(seen, sorted), runs(smoke, airy), runs(plain, first), runs(casts[0], solid[0]), runs(casts[1], solid[1]);
    drawnCards = int(seen.size() + smoke.size());
    auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
    auto *pass = SDL_BeginGPUCopyPass(cmd);
    flow(pass, cardFlow, loose.data(), Uint32(loose.size() * sizeof(Card)));
    flow(pass, orderFlow, order.data(), Uint32(order.size() * 4));
    SDL_EndGPUCopyPass(pass);
    SDL_SubmitGPUCommandBuffer(cmd);
  }
  int drawnCards = 0;

  static Mesh shaped(const Ground &g);
  static Block readBlock(const fs::path &file, const std::string &name);
  static Mesh readSolid(const fs::path &file, const std::string &name);
  bool askBlock(const std::string &name);
  void plant(Stage &stage, const std::string &name); // o bloco lido vira chão e plantas na placa
  bool askSolid(const std::string &name);
  void raise(const std::string &name); // a malha lida vai para a placa
  void settle(const std::string &key, const Mesh &g); // manda para a placa

  // --- Passadas
  SDL_GPUTextureSamplerBinding skyOf(const std::string &name) { return {name.empty() ? black : sky(name).map, around}; }
  // only: só o chão (0), só as malhas (1) ou tudo (-1).
  void land(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, float mode, bool shade, int only = -1) {
    for (const auto &key : groundKeys) {
      const auto &l = lands.at(key);
      if (only >= 0 && l.rock != (only == 1))
        continue;
      const Vec4 v{0, mode, 0, 0};
      SDL_PushGPUVertexUniformData(cmd, 1, &v, sizeof v);
      if (shade) {
        Vec4 p[5]{{0, mode, l.rock ? 1.f : 0.f, 0}, {l.layers[0], l.layers[1], l.layers[2], l.layers[3]}, {l.layers[4], l.layers[5], l.layers[6], l.layers[7]},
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
    SDL_GPUBuffer *in[3]{cardFlow.buffer, stockBuffer ? stockBuffer : cardFlow.buffer, orderFlow.buffer};
    SDL_BindGPUVertexStorageBuffers(pass, 0, in, 3);
    SDL_BindGPUFragmentStorageBuffers(pass, 0, in, 2);
    for (const auto &run : runs) {
      if (run.sheet < 0 && lit < 1)
        continue;
      SDL_GPUTextureSamplerBinding maps[3]{{black, wrap}, {flatNormal, wrap}, {flatMat, wrap}};
      if (run.sheet >= 0) {
        const auto &s = sheets[size_t(run.sheet)];
        maps[0].texture = s.color;
        if (s.normal)
          maps[1].texture = s.normal;
        if (s.mat)
          maps[2].texture = s.mat;
      }
      SDL_BindGPUFragmentSamplers(pass, 0, maps, 3);
      const Vec4 p{float(run.first), mode, run.sheet >= 0 ? sheets[size_t(run.sheet)].shrunk : 1.f, 0};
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
    SDL_BindGPUGraphicsPipeline(pass, pipe(mirrored ? "cartaor" : "cartao"));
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
    const std::string tag = mirrored ? "r" : "";
    if (!set.skyA.empty()) {
      const auto &ka = sky(set.skyA), &kb = sky(set.skyB.empty() ? set.skyA : set.skyB);
      const auto &s = set;
      const Vec4 p[7]{ka.crop, kb.crop, {ka.photo ? ka.peak : 0, kb.photo ? kb.peak : 0, 0, 0},
                      {s.farA.x, s.farA.y, s.farA.z, s.farAt}, {s.farB.x, s.farB.y, s.farB.z, s.farPatch},
                      {s.farRidge.x, s.farRidge.y, s.farRidge.z, s.farHeight}, {float(s.farRidges), s.farSnow, s.farWater, 0}};
      const SDL_GPUTextureSamplerBinding in[]{{ka.photo ? ka.photo : black, edge}, {kb.photo ? kb.photo : black, edge}, a, b, {noise, wrap}};
      SDL_BindGPUGraphicsPipeline(pass, pipe("ceu" + tag));
      SDL_BindGPUFragmentSamplers(pass, 0, in, 5);
      SDL_PushGPUFragmentUniformData(cmd, 1, p, sizeof p);
      SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    }
    const bool bare = mirrored && much.water == 0; // reflexo só do céu
    if (!groundKeys.empty() && !bare) {
      SDL_BindGPUGraphicsPipeline(pass, pipe("terreno" + tag));
      const SDL_GPUTextureSamplerBinding in[]{{groundColor, wrap}, {groundRelief, wrap}, a, b, {sunMap, compare}, {aoSoft, point}, {noise, wrap}};
      SDL_BindGPUFragmentSamplers(pass, 0, in, 7);
      land(cmd, pass, 0, true);
    }
    if (set.water && !mirrored) {
      SDL_BindGPUGraphicsPipeline(pass, pipe("agua"));
      const SDL_GPUTextureSamplerBinding in[]{{mirror, edge}, {linear, point}, a, b, {sunMap, compare}, {noise, wrap}};
      SDL_BindGPUFragmentSamplers(pass, 0, in, 6);
      SDL_DrawGPUPrimitives(pass, 220 * 180 * 6, 1, 0, 0);
    }
    if (!bare)
      paint(cmd, pass, sorted, mirrored);
    if (!bare && (mirrored || !smokeLast()))
      paint(cmd, pass, airy, mirrored);
    SDL_EndGPURenderPass(pass);
  }
  void render(SDL_GPUCommandBuffer *cmd, const FrameData &f) {
    if (much.shadows > 0) { // Sombra do sol: perto na metade esquerda do mapa, longe na direita
      const auto d = deepTarget(sunMap, 1, false);
      auto *pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &d);
      uniforms(cmd, f);
      for (int half_ = 0; half_ < 2; ++half_) {
        const SDL_GPUViewport v{float(half_ * mapSide), 0, float(mapSide), float(mapSide), 0, 1};
        const SDL_Rect sc{half_ * mapSide, 0, mapSide, mapSide};
        SDL_SetGPUViewport(pass, &v), SDL_SetGPUScissor(pass, &sc);
        if (!groundKeys.empty()) {
          SDL_BindGPUGraphicsPipeline(pass, pipe("terreno sombra"));
          land(cmd, pass, float(half_ + 1), false);
        }
        SDL_BindGPUGraphicsPipeline(pass, pipe("cartao sombra"));
        figures(cmd, pass, solid[half_], float(half_ + 1), 0);
      }
      SDL_EndGPURenderPass(pass);
    }
    { // Profundidade antes de tudo: evita pintar o que será coberto e alimenta oclusão, água e fumaça
      const auto d = deepTarget(depth, 0, false);
      auto *pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &d);
      uniforms(cmd, f);
      if (!groundKeys.empty()) {
        SDL_BindGPUGraphicsPipeline(pass, pipe("terreno fundo"));
        land(cmd, pass, 0, false, set.sightWide > 0 ? 0 : -1);
        if (set.sightWide > 0) {
          SDL_BindGPUGraphicsPipeline(pass, pipe("terreno aberto"));
          land(cmd, pass, 0, false, 1);
        }
      }
      SDL_BindGPUGraphicsPipeline(pass, pipe("cartao fundo"));
      figures(cmd, pass, first, 0, 0); // a fumaça fica de fora: ela nunca cobre o que está atrás
      SDL_EndGPURenderPass(pass);
    }
    auto quad = [&](SDL_GPUTexture *to, const char *name, const std::vector<SDL_GPUTextureSamplerBinding> &in,
                    const void *extra = nullptr, Uint32 size = 0, bool blend = false, bool useFrame = true) {
      const auto c = target(to, false, blend);
      auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
      if (useFrame)
        uniforms(cmd, f);
      full(cmd, pass, name, in, useFrame, extra, size);
      SDL_EndGPURenderPass(pass);
    };
    quad(linear, "linear", {{depth, point}});
    if (much.ao) {
      quad(ao, "oclusao", {{linear, point}});
      quad(aoSoft, "suaviza", {{ao, point}, {linear, point}});
    } else {
      auto c = target(aoSoft, true);
      c.clear_color = {1, 1, 1, 1};
      SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &c, 1, nullptr));
    }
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
      quad(clouds, "nuvens", {{linear, point}, {shape, wrap}, {noise, wrap}, a, b});
      quad(color, "funde", {{clouds, edge}, {linear, point}}, nullptr, 0, true);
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
    auto quad = [&](SDL_GPUTexture *to, const char *name, const std::vector<SDL_GPUTextureSamplerBinding> &in,
                    const Vec4 *extra, int n, bool useFrame, bool blend = false) {
      const auto c = target(to, false, blend);
      auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
      if (useFrame)
        uniforms(cmd, f);
      full(cmd, pass, name, in, useFrame, extra, Uint32(n) * Uint32(sizeof(Vec4)));
      SDL_EndGPURenderPass(pass);
    };
    quad(tiles, "ladrilho", {{motion, point}}, nullptr, 0, true);
    const Vec4 m{set.shutter * (1.f / 60) / std::max(set.dt, 1e-3f), 34.f * float(h) / 1080, 0, 0};
    quad(sharp, "movimento", {{resolved, edge}, {motion, point}, {tiles, edge}, {linear, point}}, &m, 1, true);
    for (size_t n = 0; n < bloom.size() && set.bloom > 0; ++n) {
      const Vec4 p{n == 0 ? 1.f : 0.f, 0, 0, 0};
      quad(bloom[n], "desce", {{n ? bloom[n - 1] : sharp, edge}}, &p, 1, false);
    }
    for (size_t n = set.bloom > 0 ? bloom.size() : 0; n-- > 1;) {
      const Vec4 p{1, .62f, 0, 0}; // cada nível entra por cima do anterior
      quad(bloom[n - 1], "sobe", {{bloom[n], edge}}, &p, 1, false, true);
    }
    const Vec4 p[5]{{set.bloom, set.rays, set.grain, set.vignette},
                    {set.saturation, set.contrast, much.sharp == 1 ? set.sharpen : much.sharp ? std::min(1.f, set.sharpen * 1.3f + .15f) : 0, 0},
                    {set.shadowTint.x, set.shadowTint.y, set.shadowTint.z, 0},
                    {set.lightTint.x, set.lightTint.y, set.lightTint.z, 0},
                    {set.focusNear, set.blur, 0, 0}};
    auto *screen = static_cast<SDL_GPUTexture *>(SDL_GetPointerProperty(SDL_GetTextureProperties(out), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
    check(screen, "a textura de saída do palco não é da placa");
    auto c = target(screen);
    c.cycle = false;
    auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
    uniforms(cmd, f);
    full(cmd, pass, "final", {{sharp, edge}, {bloom.empty() || set.bloom <= 0 ? black : bloom[0], edge}, {linear, edge}}, 1, p, sizeof p);
    SDL_EndGPURenderPass(pass);
  }
  void clean() {
    // Ler de novo um chão de arquivo custa quadros; o que o jogo monta por conta própria sai logo.
    std::erase_if(lands, [&](auto &e) {
      if (e.second.used + (e.second.kept ? 3600 : 240) > count)
        return false;
      SDL_ReleaseGPUBuffer(gpu, e.second.vertices), SDL_ReleaseGPUBuffer(gpu, e.second.indices);
      return true;
    });
    std::erase_if(batches, [&](auto &e) {
      const auto below = lands.find(e.first); // as plantas de um bloco duram o mesmo que o chão dele
      if (e.second.used + 240 > count || (below != lands.end() && below->second.kept))
        return false;
      if (e.second.slot >= 0)
        taken.erase(Uint32(e.second.slot));
      return true;
    });
    for (auto &s : sheets) // um minuto sem aparecer
      if (s.up && s.used + 3600 < count)
        release(s);
  }
};

Stage::Stage(SDL_Renderer *r, fs::path folder) : my(std::make_unique<Impl>(r, std::move(folder))) {}
Stage::~Stage() = default;

void Stage::begin(const Setup &setup, bool live) {
  auto &m = *my;
  m.set = setup;
  if (!m.much.bloom)
    m.set.bloom = 0;
  if (!m.much.rays)
    m.set.rays = 0;
  if (!m.much.grain)
    m.set.grain = 0;
  if (!m.much.blur)
    m.set.shutter = 0;
  m.live = live;
  ++m.count;
  m.room = 4u << 20; // na prática, uma imagem grande por quadro
  m.cards.clear(), m.cardSheets.clear(), m.groundKeys.clear();
  m.open = nullptr;
}
void Stage::detail(const Detail &d) { my->choose(d); }
void Stage::warm(const std::function<void(float)> &progress) { my->warm(progress); }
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
void Stage::closeBatch() {
  my->store(*my->open);
  my->open = nullptr;
}
// Além de ler, termina o que já chegou, um por quadro: no primeiro uso, um céu ou uma camada de chão
// ainda custaria a subida para a placa.
void Stage::preload(const std::string &name, bool ground) {
  auto &m = *my;
  auto here = [&](const auto &coming) {
    const auto it = coming.find(name);
    return it != coming.end() && m.room > 0 && it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
  };
  if (ground) {
    m.askLayer(name);
    if (here(m.layerComing))
      m.room = 0, m.layer(name);
  } else if (m.sheetOf.contains(name))
    m.ready(m.sheet(name));
  else if (m.askSky(name)) {
    if (here(m.skyComing))
      m.room = 0, m.sky(name);
  } else if (m.askSolid(name)) {
    if (here(m.solidComing))
      m.room = 0, m.raise(name);
  } else if (m.askBlock(name)) {
    if (here(m.blockComing) && !m.open)
      m.room = 0, m.plant(*this, name);
  } else
    m.ready(m.sheet(name));
}
// Da grade de alturas aos triângulos. Não toca na placa: pode rodar em outra linha de execução.
Stage::Impl::Mesh Stage::Impl::shaped(const Ground &g) {
  const int cols = int(g.x.size()), rows_ = int(g.z.size());
  check(cols >= 4 && rows_ >= 4 && int(g.h.size()) == cols * rows_, "terrain: h tem um valor por ponto da grade, coluna por coluna, com uma fileira extra em cada lado");
  check(g.weight.size() == g.layers.size() && !g.layers.empty() && g.layers.size() <= 8, "terrain: de 1 a 8 camadas, com um peso cada");
  for (const auto &q : g.weight)
    check(q.size() == g.h.size(), "terrain: cada peso tem um valor por ponto");
  Mesh out;
  out.layers = g.layers, out.size = g.size;
  auto &v = out.v;
  v.reserve(size_t((cols - 2) * (rows_ - 2)));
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
  out.narrow.reserve(size_t((cols - 3) * (inner - 1) * 6));
  for (int c = 0; c + 3 < cols; ++c)
    for (int r = 0; r + 1 < inner; ++r) {
      const Uint16 a = Uint16(c * inner + r), b = Uint16(a + 1), d = Uint16(a + inner), e = Uint16(d + 1);
      out.narrow.insert(out.narrow.end(), {a, b, e, a, e, d});
    }
  return out;
}
void Stage::Impl::settle(const std::string &key, const Mesh &g) {
  Land l;
  for (size_t i = 0; i < g.layers.size(); ++i)
    l.layers[i] = float(layer(g.layers[i])), l.size[i] = i < g.size.size() ? g.size[i] : 8;
  l.vertices = buffer(g.v.data(), Uint32(g.v.size() * sizeof(Vertex)), SDL_GPU_BUFFERUSAGE_VERTEX);
  l.wide = !g.wide.empty();
  l.count = Uint32(l.wide ? g.wide.size() : g.narrow.size());
  l.indices = l.wide ? buffer(g.wide.data(), l.count * 4, SDL_GPU_BUFFERUSAGE_INDEX) : buffer(g.narrow.data(), l.count * 2, SDL_GPU_BUFFERUSAGE_INDEX);
  lands.emplace(key, l);
}
// Lê um arquivo do palco em ordem, sem passar do fim.
struct Reader {
  std::string data, cut; // cut: o que dizer se faltar um pedaço
  size_t at = 0;
  void bytes(void *to, size_t n) {
    check(n <= data.size() - at, cut);
    std::memcpy(to, data.data() + at, n);
    at += n;
  }
  Uint32 number() {
    Uint32 v = 0;
    bytes(&v, 4);
    return v;
  }
  std::string word() {
    std::string s(std::min<size_t>(number(), 200), ' ');
    bytes(s.data(), s.size());
    return s;
  }
};
Stage::Impl::Block Stage::Impl::readBlock(const fs::path &file, const std::string &name) {
  Reader in{readFile(file), "bloco cortado: " + name};
  char mark[8];
  in.bytes(mark, 8);
  check(!std::memcmp(mark, "PALCO1", 6), "não é um bloco do palco: " + name);
  const Uint32 cols = in.number(), rows_ = in.number(), layers = in.number();
  check(cols <= 4096 && rows_ <= 4096 && layers >= 1 && layers <= 8, "bloco com medidas inválidas: " + name);
  Ground g;
  for (Uint32 i = 0; i < layers; ++i) {
    float size;
    in.bytes(&size, 4);
    g.size.push_back(size);
    g.layers.push_back(in.word());
  }
  const size_t n = size_t(cols) * rows_;
  g.x.resize(cols), g.z.resize(rows_), g.h.resize(n);
  in.bytes(g.x.data(), cols * 4), in.bytes(g.z.data(), rows_ * 4), in.bytes(g.h.data(), n * 4);
  std::vector<Uint8> w(n);
  for (Uint32 i = 0; i < layers; ++i) {
    in.bytes(w.data(), n);
    auto &to = g.weight.emplace_back(n);
    for (size_t k = 0; k < n; ++k)
      to[k] = float(w[k]) / 255;
  }
  Block out;
  out.mesh = shaped(g);
  for (Uint32 i = 0, count = in.number(); i < count && i < 65536; ++i)
    out.ids.push_back(in.word());
  const Uint32 count = in.number();
  check(count <= (in.data.size() - in.at) / sizeof(Planted), in.cut);
  out.plants.resize(count);
  in.bytes(out.plants.data(), count * sizeof(Planted));
  for (const auto &p : out.plants)
    check(p.id < out.ids.size(), "bloco " + name + ": figura fora da lista");
  return out;
}
bool Stage::Impl::askBlock(const std::string &name) {
  if ((lands.contains(name) && batches.contains(name)) || blockComing.contains(name))
    return true;
  if (absent.contains(name))
    return false;
  const auto file = findAsset(assets, name, {".bloco"});
  if (file.empty()) {
    absent.insert(name);
    return false;
  }
  blockComing[name] = std::async(std::launch::async, [file, name] { return readBlock(file, name); });
  return true;
}
// Formato, sem espaços: "MALHA1\0\0", camadas, pontos e índices (u32); por camada, tamanho (f32) e nome (u32 e bytes);
// por ponto, x y z (f32), normal e luz do ambiente (4 × i8) e pesos das 8 camadas (u8); por fim, os índices (u32), três por triângulo.
Stage::Impl::Mesh Stage::Impl::readSolid(const fs::path &file, const std::string &name) {
  Reader in{readFile(file), "malha cortada: " + name};
  char mark[8];
  Uint32 head[3];
  in.bytes(mark, 8), in.bytes(head, sizeof head);
  check(!std::memcmp(mark, "MALHA1", 6), "não é uma malha do palco: " + name);
  check(head[0] >= 1 && head[0] <= 8 && head[1] >= 3 && head[1] < 1u << 22 && head[2] >= 3 && head[2] % 3 == 0 && head[2] < 1u << 25, "malha com medidas inválidas: " + name);
  Mesh out;
  for (Uint32 i = 0; i < head[0]; ++i) {
    float size;
    in.bytes(&size, 4);
    out.size.push_back(size);
    out.layers.push_back(in.word());
  }
  out.v.resize(head[1]), out.wide.resize(head[2]);
  in.bytes(out.v.data(), out.v.size() * sizeof(Vertex)), in.bytes(out.wide.data(), out.wide.size() * 4);
  for (const auto i : out.wide)
    check(i < head[1], "malha " + name + ": índice fora da lista de pontos");
  return out;
}
bool Stage::Impl::askSolid(const std::string &name) {
  if (lands.contains(name) || solidComing.contains(name))
    return true;
  const auto file = findAsset(assets, name, {".malha"});
  if (file.empty())
    return false;
  solidComing[name] = std::async(std::launch::async, [file, name] { return readSolid(file, name); });
  return true;
}
void Stage::ground(const std::string &key, const std::function<Ground()> &make) {
  auto &m = *my;
  if (!m.lands.contains(key))
    m.settle(key, Impl::shaped(make()));
  m.lands.at(key).used = m.count;
  m.groundKeys.push_back(key);
}
void Stage::chunk(const std::string &name) {
  auto &m = *my;
  if (!m.lands.contains(name) || !m.batches.contains(name)) {
    check(m.askBlock(name), "bloco não encontrado em assets/: " + name + ".bloco");
    m.plant(*this, name);
  }
  m.lands.at(name).used = m.count;
  m.groundKeys.push_back(name);
  hasBatch(name);
  // Quem usa o bloco 12 logo pede o 13: ele já fica lido.
  const auto digits = name.find_last_not_of("0123456789") + 1;
  if (digits < name.size() && name.size() - digits < 9)
    m.askBlock(name.substr(0, digits) + std::to_string(std::stoi(name.substr(digits)) + 1));
}
void Stage::Impl::plant(Stage &stage, const std::string &name) {
  const auto got = blockComing.at(name).get();
  blockComing.erase(name);
  if (!lands.contains(name))
    settle(name, got.mesh);
  lands.at(name).kept = true, lands.at(name).used = count;
  if (batches.contains(name))
    return;
  std::vector<const Figure *> figures_;
  for (const auto &id : got.ids) {
    const auto cut = id.find(':');
    check(cut != std::string::npos, "bloco " + name + ": figura sem mapa: " + id);
    figures_.push_back(&stage.figure(id.substr(0, cut), id.substr(cut + 1)));
  }
  stage.openBatch(name);
  open->wild = true;
  for (const auto &c : got.plants) {
    Card k{};
    k.at = {c.x, c.y, c.z, c.shape ? float(c.shape % 16 - 8) * .011f : 0};
    k.rect = {c.scale, float(c.flip), c.shape ? 1 + float(c.shape / 16 - 8) * .045f : 0, 0};
    k.tint = {c.r, c.g, c.b, 1};
    k.kind = {c.wind, 0, 0, 0};
    k.stripe.w = c.through;
    stage.card(*figures_[c.id], k);
  }
  stage.closeBatch();
}
void Stage::Impl::raise(const std::string &name) {
  const auto got = solidComing.at(name).get();
  solidComing.erase(name);
  settle(name, got);
  auto &l = lands.at(name);
  l.rock = l.kept = true, l.used = count;
}
void Stage::solid(const std::string &name) {
  auto &m = *my;
  if (!m.lands.contains(name)) {
    check(m.askSolid(name), "malha não encontrada em assets/: " + name + ".malha");
    m.raise(name);
  }
  m.lands.at(name).used = m.count;
  m.groundKeys.push_back(name);
}
SDL_Texture *Stage::finish(int w, int h) {
  auto &m = *my;
  m.targets(w, h, std::clamp(m.set.quality, .4f, 1.f) * std::clamp(m.much.scale, .3f, 2.f));
  m.prepare();
  drawn = m.drawnCards;
  auto halton = [](int i, int base) {
    float f = 1, r = 0;
    for (; i > 0; i /= base)
      f /= float(base), r += f * float(i % base);
    return r;
  };
  // Sem a suavização não há história: o ruído fica parado, em vez de ferver.
  const bool aa = m.much.aa >= 3, shapes = m.much.aa == 2 || m.much.aa == 4;
  const int samples = m.live || !aa ? 1 : 16;
  for (int n = 0; n < samples; ++n) {
    const int index = !aa ? 0 : m.live ? int(m.count % 1024) : n;
    const float jx = aa ? halton(index % 16 + 1, 2) - .5f : 0, jy = aa ? halton(index % 16 + 1, 3) - .5f : 0;
    auto f = m.frame(jx, jy, index);
    auto *cmd = SDL_AcquireGPUCommandBuffer(m.gpu);
    check(cmd, SDL_GetError());
    m.render(cmd, f);
    const int now = m.turn ^ 1;
    const Vec4 p{m.live || !aa ? (m.fresh || !aa ? 1.f : .09f) : 1 / float(n + 1), m.live || !aa ? 0.f : 1.f, shapes ? 1.f : 0.f, 0};
    auto quad = [&](SDL_GPUTexture *to, const char *name, const std::vector<SDL_GPUTextureSamplerBinding> &in, bool clear = false) {
      const auto c = Impl::target(to, clear);
      auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
      m.uniforms(cmd, f);
      m.full(cmd, pass, name, in, 1, nullptr, 0);
      SDL_EndGPURenderPass(pass);
    };
    if (m.flat)
      quad(m.flat, "aperta", {{m.color, m.point}});
    if (shapes) {
      quad(m.edges, "borda", {{m.flat, m.edge}}, true);
      quad(m.weights, "peso", {{m.edges, m.edge}, {m.areaMap, m.edge}, {m.searchMap, m.point}});
      quad(m.smooth, "mescla", {{m.flat, m.edge}, {m.weights, m.edge}});
    }
    const auto c = Impl::target(m.history[now]);
    auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
    m.uniforms(cmd, f);
    if (m.much.aa == 1)
      m.full(cmd, pass, "rapida", {{m.flat, m.edge}}, 1, nullptr, 0);
    else
      m.full(cmd, pass, "temporal", {{shapes ? m.smooth : m.color, m.point}, {m.history[m.turn], m.edge}, {m.motion, m.point}, {m.linear, m.point}}, 1, &p, sizeof p);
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
