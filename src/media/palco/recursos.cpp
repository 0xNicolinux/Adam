// Texturas, buffers e envio de dados para a placa.
#include "interno.hpp"

namespace adam {
Stage::Impl::Impl(SDL_Renderer *renderer, fs::path folder) : r(renderer), gpu(SDL_GetGPURendererDevice(renderer)), assets(std::move(folder) / "assets") {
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
Stage::Impl::~Impl() {
  SDL_WaitForGPUIdle(gpu);
  dropTargets();
  for (auto &s : sheets)
    release(s);
  for (auto &[_, all] : trucks)
    for (auto *t : all)
      SDL_ReleaseGPUTransferBuffer(gpu, t);
  for (auto &[_, all] : idle)
    for (auto *t : all)
      SDL_ReleaseGPUTexture(gpu, t);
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
void Stage::Impl::shadowSize() {
  const int side = much.shadows >= 3 ? 4096 : much.shadows == 2 ? 2048 : much.shadows == 1 ? 1024 : 16;
  if (side == mapSide)
    return;
  SDL_ReleaseGPUTexture(gpu, sunMap);
  mapSide = side;
  sunMap = texture(depthFormat, side * 2, side, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
}
void Stage::Impl::choose(const Detail &d) {
  const bool sheets_ = d.textures != much.textures, sizes = d.clouds != much.clouds || d.water != much.water || d.aa != much.aa;
  much = d;
  shadowSize();
  if (sheets_)
    for (auto &s : sheets) // voltam do disco no tamanho novo
      release(s);
  if (sizes)
    dropTargets();
}
SDL_GPUTexture *Stage::Impl::texture(SDL_GPUTextureFormat format, int tw, int th, Uint32 usage, int levels, int layers, SDL_GPUTextureType type) {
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
std::pair<SDL_GPUTransferBuffer *, Uint32> Stage::Impl::truck(Uint32 size) {
  Uint32 room = 1u << 16;
  while (room < size)
    room *= 2;
  {
    const std::lock_guard hold(truckLock);
    if (auto &pool = trucks[room]; !pool.empty()) {
      auto *b = pool.back();
      pool.pop_back();
      return {b, room};
    }
  }
  const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, room, 0};
  return {SDL_CreateGPUTransferBuffer(gpu, &info), room};
}
void Stage::Impl::park(std::pair<SDL_GPUTransferBuffer *, Uint32> t) {
  const std::lock_guard hold(truckLock);
  if (auto &pool = trucks[t.second]; pool.size() < 2 && t.second <= 32u << 20)
    pool.push_back(t.first);
  else
    SDL_ReleaseGPUTransferBuffer(gpu, t.first);
}
void Stage::Impl::copy(SDL_GPUTransferBuffer *b, const void *data, size_t size, bool cycle) {
  check(b, SDL_GetError());
  auto *to = SDL_MapGPUTransferBuffer(gpu, b, cycle);
  check(to, std::string("a placa de vídeo ficou sem memória: ") + SDL_GetError());
  std::memcpy(to, data, size);
  SDL_UnmapGPUTransferBuffer(gpu, b);
}
void Stage::Impl::upload(SDL_GPUTexture *t, const void *data, int pixel, int tw, int th, int layer, bool mips, int deep) {
  const auto space = truck(Uint32(tw * th * deep * pixel));
  auto *b = space.first;
  copy(b, data, size_t(tw * th * deep * pixel), true);
  auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
  auto *pass = SDL_BeginGPUCopyPass(cmd);
  const SDL_GPUTextureTransferInfo from{b, 0, Uint32(tw), Uint32(th)};
  const SDL_GPUTextureRegion to{t, 0, Uint32(deep > 1 ? 0 : layer), 0, 0, 0, Uint32(tw), Uint32(th), Uint32(deep)};
  SDL_UploadToGPUTexture(pass, &from, &to, false);
  SDL_EndGPUCopyPass(pass);
  if (mips)
    SDL_GenerateMipmapsForGPUTexture(cmd, t);
  SDL_SubmitGPUCommandBuffer(cmd);
  park(space);
}
SDL_GPUBuffer *Stage::Impl::buffer(const void *data, Uint32 size, Uint32 usage) {
  const SDL_GPUBufferCreateInfo info{usage, size, 0};
  auto *b = SDL_CreateGPUBuffer(gpu, &info);
  check(b, SDL_GetError());
  send(b, 0, data, size);
  return b;
}
void Stage::Impl::send(SDL_GPUBuffer *b, Uint32 where, const void *data, Uint32 size) {
  const auto space = truck(size);
  auto *t = space.first;
  copy(t, data, size, true);
  auto *cmd = SDL_AcquireGPUCommandBuffer(gpu);
  auto *pass = SDL_BeginGPUCopyPass(cmd);
  const SDL_GPUTransferBufferLocation from{t, 0};
  const SDL_GPUBufferRegion to{b, where, size};
  SDL_UploadToGPUBuffer(pass, &from, &to, false);
  SDL_EndGPUCopyPass(pass);
  SDL_SubmitGPUCommandBuffer(cmd);
  park(space);
}
void Stage::Impl::flow(SDL_GPUCopyPass *pass, Flow &f, const void *data, Uint32 size) {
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
void Stage::Impl::makeSamplers() {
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
} // namespace adam
