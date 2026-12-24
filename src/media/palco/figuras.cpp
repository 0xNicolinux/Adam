// Figuras: guarda, escolhe as visíveis, ordena e manda para a placa.
#include "interno.hpp"

namespace adam {
Stage::Impl::Brief Stage::Impl::brief(const Card &c, int sheet) {
  const auto &q = c.rect;
  const float reach = c.kind.w > 1.5f ? 1e4f : std::hypot(std::max(std::abs(q.x), std::abs(q.x + q.z)), std::max(std::abs(q.y), std::abs(q.y + q.w)));
  return {c.at.x, c.at.y, c.at.z, reach, sheet, c.kind.w};
}
void Stage::Impl::store(Batch &b) {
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
void Stage::Impl::gather(std::vector<Item> &v) {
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
void Stage::Impl::rank() {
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
void Stage::Impl::prepare() {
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
} // namespace adam
