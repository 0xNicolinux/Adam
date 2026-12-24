// Miolo do palco, dividido em: recursos (memória da placa), acervo (imagens, céus e camadas), ruido, pipelines,
// quadro (alvos, câmera e luz do quadro), figuras (escolha e ordem), chao (grades, blocos e malhas) e passadas.
#pragma once
#include "palco.hpp"
#include "core/json.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <numbers>
#include <set>
#include <thread>
#include <tuple>

namespace adam {
inline constexpr float pi = std::numbers::pi_v<float>;
inline constexpr int envW = 512, envH = 256, envLevels = 7, layerSide = 1024, maxLayers = 32;
inline constexpr auto hdr = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
inline constexpr auto depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 unit(Vec3 a) { return a * (1 / std::max(std::sqrt(dot(a, a)), 1e-6f)); }
inline Mat4 rows(Vec4 a, Vec4 b, Vec4 c, Vec4 d) {
  return {a.x, b.x, c.x, d.x, a.y, b.y, c.y, d.y, a.z, b.z, c.z, d.z, a.w, b.w, c.w, d.w};
}
inline Mat4 moved(Mat4 m, Vec3 t) { // m * translação
  for (int i = 0; i < 4; ++i)
    m[size_t(12 + i)] += m[size_t(i)] * t.x + m[size_t(4 + i)] * t.y + m[size_t(8 + i)] * t.z;
  return m;
}

struct FrameData { // igual ao bloco Frame de comum.glsl
  Mat4 vp, vpNow, vpOld, sunNear, sunFar;
  Vec4 eye, right, ahead, lens, size, sun, sunColor, env, fog, fogColor, wind, water, waterDeep,
      waterClear, cloud, cloudColor, bounce, detail, misc, sight, jitter, sh[9];
};
struct Vertex {
  float x, y, z;
  Sint8 n[4];
  Uint8 w0[4], w1[4];
};
inline Uint16 half(float f) { // 32 → 16 bits, sem negativos nem infinitos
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
struct Pixels { // imagem já decodificada, à espera de subir para a placa
  int w = 0, h = 0;
  std::vector<Uint8> data;
  int packed = 0; // níveis já reduzidos e comprimidos em BC7; 0 é RGBA comum
  int full = 0;   // largura original, quando comprimida
};
fs::path findPixels(const fs::path &assets, const std::string &name);
Pixels plainPixels(const fs::path &file);
Pixels anyPixels(const fs::path &file, bool color, int skip = 0);

struct Stage::Impl {
  SDL_Renderer *r;
  SDL_GPUDevice *gpu;
  fs::path assets;
  Setup set;
  Detail much;
  int mapSide = 0; // lado de cada metade do mapa de sombra
  bool live = false;

  struct Made { // o que a outra linha de execução entrega: imagens já na placa
    std::array<SDL_GPUTexture *, 3> map{};
    float w = 1, h = 1, shrunk = 1;
  };
  struct Sheet {
    std::string name;
    SDL_GPUTexture *color = nullptr, *normal = nullptr, *mat = nullptr;
    std::future<Made> coming;
    bool up = false;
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
  static Brief brief(const Card &c, int sheet);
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
  void store(Batch &b);
  std::vector<Sheet> sheets;
  std::map<std::string, int> sheetOf;
  std::map<std::string, std::map<std::string, Figure>> maps;
  std::map<std::string, Sky> skies;
  std::map<std::string, std::future<SkyData>> skyComing;
  std::map<std::string, std::future<std::array<Pixels, 2>>> layerComing;
  std::map<std::string, std::future<Block>> blockComing;
  std::map<std::string, std::future<Mesh>> solidComing;
  std::set<std::string> absent; // blocos vizinhos que não existem
  size_t room = 0;              // quantos preparos pesados ainda cabem neste quadro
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
  int w = 0, h = 0, outW = 0, outH = 0; // cena e saída: o temporal junta as amostras direto no tamanho da saída
  int pastW = 0, pastH = 0;            // a história: a saída, ou a cena quando ela é maior
  SDL_GPUTexture *depth = nullptr, *linear[2]{}, *ao = nullptr, *aoSoft = nullptr, *mirror = nullptr, *mirrorDepth = nullptr,
                 *color = nullptr, *motion = nullptr, *clouds = nullptr, *history[2]{}, *tiles = nullptr, *sharp = nullptr,
                 *flat = nullptr, *smooth = nullptr, *fitted = nullptr, *edges = nullptr, *weights = nullptr; // só quando a suavização escolhida usa
  std::vector<SDL_GPUTexture *> bloom;
  SDL_Texture *out = nullptr;
  int turn = 0;
  bool fresh = true;
  Mat4 lastVp{};
  Vec3 lastEye{};

  Impl(SDL_Renderer *renderer, fs::path folder);
  ~Impl();

  void shadowSize();
  void choose(const Detail &d);

  // --- Recursos
  SDL_GPUTexture *texture(SDL_GPUTextureFormat format, int tw, int th, Uint32 usage, int levels = 1, int layers = 1, SDL_GPUTextureType type = SDL_GPU_TEXTURETYPE_2D);
  // Memória de envio reaproveitada: criar uma por imagem custava uma alocação do driver em cada subida.
  std::map<Uint32, std::vector<SDL_GPUTransferBuffer *>> trucks;
  std::mutex truckLock, loading; // loading: uma imagem grande por vez, para não travar a fila que o jogo usa
  std::pair<SDL_GPUTransferBuffer *, Uint32> truck(Uint32 size);
  void park(std::pair<SDL_GPUTransferBuffer *, Uint32> t);
  // Copia para a memória de envio; sem memória, avisa em vez de escrever no vazio.
  void copy(SDL_GPUTransferBuffer *b, const void *data, size_t size, bool cycle = false);
  void upload(SDL_GPUTexture *t, const void *data, int pixel, int tw, int th, int layer = 0, bool mips = false, int deep = 1);
  SDL_GPUBuffer *buffer(const void *data, Uint32 size, Uint32 usage);
  void send(SDL_GPUBuffer *b, Uint32 where, const void *data, Uint32 size);
  void flow(SDL_GPUCopyPass *pass, Flow &f, const void *data, Uint32 size);
  void makeSamplers();
  void makeNoise();
  // Texturas de folhas que saíram, por formato e medidas. Reaproveitar evita que a SDL recompacte a memória da placa
  // no meio do jogo. A outra linha de execução também pega daqui.
  using Size_ = std::tuple<SDL_GPUTextureFormat, int, int, int>;
  std::map<Size_, std::vector<SDL_GPUTexture *>> idle;
  std::map<SDL_GPUTexture *, Size_> sizeOf;
  size_t idleBytes = 0;
  std::mutex idleLock;
  void retire(SDL_GPUTexture *t);
  void release(Sheet &s);
  int sheet(const std::string &name);
  static int levels(int a, int b) { return int(std::floor(std::log2(float(std::max(a, b))))) + 1; }
  SDL_GPUTextureFormat formatOf(const Pixels &p, bool color);
  // Sobe todos os níveis: prontos, se vierem comprimidos; senão, a placa faz as reduções.
  void fill(SDL_GPUTexture *t, const Pixels &p, int layer = 0);
  SDL_GPUTexture *image(const Pixels &p, bool color);
  // Lê em outra linha de execução. Na janela a figura aparece quando chega; na captura, espera.
  bool ready(int index);
  void askLayer(const std::string &name);
  int layer(const std::string &name);
  bool askSky(const std::string &name);
  static SkyData readSky(const fs::path &assets, const std::string &name);
  Sky &sky(const std::string &name);

  // --- Shaders e pipelines, montados no primeiro uso
  SDL_GPUShader *shader(const std::string &name, int samplers, int buffers, int uniforms);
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
  static const std::map<std::string, Recipe> &recipes();
  SDL_GPUGraphicsPipeline *pipe(const std::string &key);
  // O driver só compila de verdade ao montar o pipeline. Feito no primeiro uso, trava o voo por um instante.
  void warm(const std::function<void(float)> &progress);
  SDL_GPUGraphicsPipeline *build(const std::string &key, const Recipe &how) const;
  // Passada de tela cheia. frame: 1 quando o shader usa o bloco Frame.
  void full(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::string &name, const std::vector<SDL_GPUTextureSamplerBinding> &in, int frame, const void *extra, Uint32 size);

  // --- Alvos
  void dropTargets();
  void targets(int nw, int nh, float quality);

  // --- Câmera e quadro
  Mat4 projection(const Setup &s, float jx, float jy, float aspect) const;
  static constexpr float near_ = .5f;
  float logicalW = 960, logicalH = 540;
  float halfW() const { return logicalW / 2; }
  float halfH() const { return logicalH / 2; }

  Mat4 sunMatrix(float size, float at) const;
  FrameData frame(float jx, float jy, int index);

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
  void gather(std::vector<Item> &v);
  // Ordena por chaves de 64 bits, 11 por vez.
  void rank();
  void prepare();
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
  void land(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, float mode, bool shade, int only = -1);
  void figures(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::vector<Run> &runs, float mode, int lit);
  void uniforms(SDL_GPUCommandBuffer *cmd, const FrameData &f);
  static SDL_GPUColorTargetInfo target(SDL_GPUTexture *t, bool clear = false, bool keep = false);
  static SDL_GPUDepthStencilTargetInfo deepTarget(SDL_GPUTexture *t, float clear, bool keep);
  // As nuvens entram por cima da cena pronta. Fumaça e riscos próximos não têm profundidade para se
  // defender delas, então vêm depois, a não ser que a câmera esteja dentro da camada.
  bool smokeLast() const { return set.dense > 0 && !airy.empty() && (set.eye.y < set.cloudBase || set.eye.y > set.cloudTop); }
  void paint(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::vector<Run> &runs, bool mirrored);
  // Céu, chão, água e figuras num par de alvos: a cena ou o reflexo dela.
  void scene(SDL_GPUCommandBuffer *cmd, const FrameData &f, bool mirrored);
  void render(SDL_GPUCommandBuffer *cmd, const FrameData &f);
  void finish(SDL_GPUCommandBuffer *cmd, const FrameData &f, SDL_GPUTexture *resolved);
  void clean();
};
} // namespace adam
