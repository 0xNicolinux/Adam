// A interface do palco: o que o jogo pede em cada quadro. O miolo está em interno.hpp.
#include "interno.hpp"

namespace adam {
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
  m.room = 1; // um céu, uma camada de chão ou um bloco por quadro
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
  // Quanto mais a saída cresce, mais pontos diferentes o tremido precisa visitar.
  const float grow = std::max(1.f, float(w) / float(m.w));
  const int spots = m.live ? std::clamp(int(16 * grow * grow), 16, 64) : 16;
  const Vec4 past{float(m.pastW), float(m.pastH), 1 / float(m.pastW), 1 / float(m.pastH)};
  for (int n = 0; n < samples; ++n) {
    const int index = !aa ? 0 : m.live ? int(m.count % 1024) : n;
    const float jx = aa ? halton(index % spots + 1, 2) - .5f : 0, jy = aa ? halton(index % spots + 1, 3) - .5f : 0;
    auto f = m.frame(jx, jy, index);
    auto *cmd = SDL_AcquireGPUCommandBuffer(m.gpu);
    check(cmd, SDL_GetError());
    m.turn ^= 1; // render já grava a profundidade no lado novo
    m.render(cmd, f);
    const int now = m.turn, old = now ^ 1;
    auto quad = [&](SDL_GPUTexture *to, const char *name, const std::vector<SDL_GPUTextureSamplerBinding> &in, const std::vector<Vec4> &extra = {}, bool clear = false) {
      const auto c = Impl::target(to, clear);
      auto *pass = SDL_BeginGPURenderPass(cmd, &c, 1, nullptr);
      m.uniforms(cmd, f);
      m.full(cmd, pass, name, in, 1, extra.data(), Uint32(extra.size() * sizeof(Vec4)));
      SDL_EndGPURenderPass(pass);
    };
    if (m.flat || !aa)
      quad(m.flat ? m.flat : m.history[now], "aperta", {{m.color, m.point}});
    if (shapes) {
      quad(m.edges, "borda", {{m.flat, m.edge}}, {}, true);
      quad(m.weights, "peso", {{m.edges, m.edge}, {m.areaMap, m.edge}, {m.searchMap, m.point}});
      quad(aa ? m.smooth : m.history[now], "mescla", {{m.flat, m.edge}, {m.weights, m.edge}});
    }
    if (m.much.aa == 1)
      quad(m.history[now], "rapida", {{m.flat, m.edge}});
    if (aa) {
      const Vec4 p{m.live ? (m.fresh ? 1.f : 0.f) : (n == 0 ? 1.f : 0.f), m.live ? 0.f : 1.f, shapes ? 1.f : 0.f, 14 + 10 * (grow - 1)};
      quad(m.history[now], "temporal", {{shapes ? m.smooth : m.color, m.point}, {m.history[old], m.edge}, {m.motion, m.point}, {m.linear[now], m.point}, {m.linear[old], m.point}}, {p, past});
    }
    if (n + 1 == samples) {
      m.lastVp = f.vpNow, m.lastEye = m.set.eye;
      auto *done = m.history[now];
      if (m.fitted)
        quad(done = m.fitted, "ajusta", {{m.history[now], m.point}}, {{float(w), float(h), 1 / float(w), 1 / float(h)}});
      // O acabamento inteiro acontece no tamanho da saída.
      f.size = {float(w), float(h), 1 / float(w), 1 / float(h)};
      m.finish(cmd, f, done);
    }
    check(SDL_SubmitGPUCommandBuffer(cmd), SDL_GetError());
  }
  m.fresh = false;
  m.clean();
  return m.out;
}
} // namespace adam
