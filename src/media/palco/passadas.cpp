// A ordem das passadas de um quadro.
#include "interno.hpp"

namespace adam {
void Stage::Impl::land(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, float mode, bool shade, int only) {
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
void Stage::Impl::figures(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::vector<Run> &runs, float mode, int lit) {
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
void Stage::Impl::uniforms(SDL_GPUCommandBuffer *cmd, const FrameData &f) {
  SDL_PushGPUVertexUniformData(cmd, 0, &f, sizeof f);
  SDL_PushGPUFragmentUniformData(cmd, 0, &f, sizeof f);
}
SDL_GPUColorTargetInfo Stage::Impl::target(SDL_GPUTexture *t, bool clear, bool keep) {
  SDL_GPUColorTargetInfo c{};
  c.texture = t;
  c.load_op = keep ? SDL_GPU_LOADOP_LOAD : clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_DONT_CARE;
  c.store_op = SDL_GPU_STOREOP_STORE;
  c.cycle = false; // a fila é uma só e já espera a vez: com cópias, a SDL duplicava centenas de megabytes em pleno voo
  return c;
}
SDL_GPUDepthStencilTargetInfo Stage::Impl::deepTarget(SDL_GPUTexture *t, float clear, bool keep) {
  SDL_GPUDepthStencilTargetInfo d{};
  d.texture = t, d.clear_depth = clear;
  d.load_op = keep ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
  d.store_op = SDL_GPU_STOREOP_STORE;
  d.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, d.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
  d.cycle = false;
  return d;
}
void Stage::Impl::paint(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::vector<Run> &runs, bool mirrored) {
  SDL_BindGPUGraphicsPipeline(pass, pipe(mirrored ? "cartaor" : "cartao"));
  const SDL_GPUTextureSamplerBinding in[]{skyOf(set.skyA), skyOf(set.skyB.empty() ? set.skyA : set.skyB), {sunMap, compare}, {aoSoft, point}, {noise, wrap}, {linear[turn], point}, {sunMap, point}};
  SDL_BindGPUFragmentSamplers(pass, 3, in, 7);
  figures(cmd, pass, runs, 0, 1);
}
void Stage::Impl::scene(SDL_GPUCommandBuffer *cmd, const FrameData &f, bool mirrored) {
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
    const SDL_GPUTextureSamplerBinding in[]{{groundColor, wrap}, {groundRelief, wrap}, a, b, {sunMap, compare}, {aoSoft, point}, {noise, wrap}, {sunMap, point}};
    SDL_BindGPUFragmentSamplers(pass, 0, in, 8);
    land(cmd, pass, 0, true);
  }
  if (set.water && !mirrored) {
    SDL_BindGPUGraphicsPipeline(pass, pipe("agua"));
    const SDL_GPUTextureSamplerBinding in[]{{mirror, edge}, {linear[turn], point}, a, b, {sunMap, compare}, {noise, wrap}, {sunMap, point}};
    SDL_BindGPUFragmentSamplers(pass, 0, in, 7);
    SDL_DrawGPUPrimitives(pass, 220 * 180 * 6, 1, 0, 0);
  }
  if (!bare)
    paint(cmd, pass, sorted, mirrored);
  if (!bare && (mirrored || !smokeLast()))
    paint(cmd, pass, airy, mirrored);
  SDL_EndGPURenderPass(pass);
}
void Stage::Impl::render(SDL_GPUCommandBuffer *cmd, const FrameData &f) {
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
  quad(linear[turn], "linear", {{depth, point}});
  if (much.ao) {
    quad(ao, "oclusao", {{linear[turn], point}});
    quad(aoSoft, "suaviza", {{ao, point}, {linear[turn], point}});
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
    quad(clouds, "nuvens", {{linear[turn], point}, {shape, wrap}, {noise, wrap}, a, b});
    quad(color, "funde", {{clouds, edge}, {linear[turn], point}}, nullptr, 0, true);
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
void Stage::Impl::finish(SDL_GPUCommandBuffer *cmd, const FrameData &f, SDL_GPUTexture *resolved) {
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
  const Vec4 m{set.shutter * (1.f / 60) / std::max(set.dt, 1e-3f), 34.f * float(outH) / 1080, 0, 0};
  quad(sharp, "movimento", {{resolved, edge}, {motion, point}, {tiles, edge}, {linear[turn], point}}, &m, 1, true);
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
  full(cmd, pass, "final", {{sharp, edge}, {bloom.empty() || set.bloom <= 0 ? black : bloom[0], edge}, {linear[turn], edge}}, 1, p, sizeof p);
  SDL_EndGPURenderPass(pass);
}
void Stage::Impl::clean() {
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
} // namespace adam
