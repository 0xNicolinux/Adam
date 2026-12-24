// Grades de altura, blocos prontos e malhas livres.
#include "interno.hpp"

namespace adam {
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
} // namespace adam
