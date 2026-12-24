#include "placa.hpp"
#include "core/json.hpp"
#include "shaders.hpp"
#include <algorithm>
#include <bit>
#include <cstring>

namespace adam {
Board::Board(SDL_Renderer *renderer)
    : r(renderer), device(static_cast<SDL_GPUDevice *>(SDL_GetPointerProperty(
                       SDL_GetRendererProperties(renderer), SDL_PROP_RENDERER_GPU_DEVICE_POINTER, nullptr))) {
  check(device, "o renderizador não usa a placa de vídeo");
  for (const auto &[name, uniforms] : {std::pair{"reduz", 1}, {"gauss", 1}, {"amplia", 0}, {"limita", 0}, {"entrega", 0}}) {
    const auto file = std::string("tela_") + name + ".frag";
    const auto *code = std::find_if(std::begin(shaderCodes), std::end(shaderCodes), [&](const auto &c) { return file == c.name; });
    check(code != std::end(shaderCodes), "shader ausente: " + file);
    SDL_GPUShaderCreateInfo i{};
    i.code = code->data, i.code_size = code->size, i.entrypoint = "main";
    i.format = SDL_GPU_SHADERFORMAT_SPIRV, i.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
    i.num_samplers = 1, i.num_uniform_buffers = Uint32(uniforms);
    auto *shader = SDL_CreateGPUShader(device, &i);
    check(shader, file + ": " + SDL_GetError());
    shaders[name] = shader;
    states[name] = make(name);
  }
}
Board::~Board() {
  off();
  for (const auto &[_, state] : cuts)
    SDL_DestroyGPURenderState(state);
  for (const auto &[_, state] : states)
    SDL_DestroyGPURenderState(state);
  for (const auto &[_, shader] : shaders)
    SDL_ReleaseGPUShader(device, shader);
}
SDL_GPURenderState *Board::make(const char *shader) const {
  SDL_GPURenderStateCreateInfo i{};
  i.fragment_shader = shaders.at(shader);
  auto *state = SDL_CreateGPURenderState(r, &i);
  check(state, SDL_GetError());
  return state;
}
void Board::use(const char *shader) const { SDL_SetGPURenderState(r, states.at(shader)); }
void Board::blur(float dx, float dy, float sigma) const {
  const float how[4] = {dx, dy, sigma, 0};
  SDL_SetGPURenderStateFragmentUniforms(states.at("gauss"), 0, how, sizeof how);
  use("gauss");
}
void Board::reduce(const SDL_FRect &s) const {
  if (cuts.size() > 2000) { // recortes que andam (fundo rolando) criam um por quadro
    off();
    for (const auto &[_, state] : cuts)
      SDL_DestroyGPURenderState(state);
    cuts.clear();
  }
  auto &state = cuts[{s.x, s.y, s.w, s.h}];
  if (!state) {
    state = make("reduz");
    const float area[4] = {s.x, s.y, s.x + s.w, s.y + s.h};
    SDL_SetGPURenderStateFragmentUniforms(state, 0, area, sizeof area);
  }
  SDL_SetGPURenderState(r, state);
}
Board::Texture Board::image(const void *pixels, int w, int h, bool mips, bool deep) const {
  const auto size = Uint32(w) * Uint32(h) * (deep ? 8u : 4u);
  SDL_GPUTextureCreateInfo i{};
  i.format = deep ? SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  i.width = Uint32(w), i.height = Uint32(h), i.layer_count_or_depth = 1;
  i.num_levels = mips ? Uint32(std::bit_width(unsigned(std::max(w, h)))) : 1;
  i.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (i.num_levels > 1 ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0u);
  auto *made = SDL_CreateGPUTexture(device, &i);
  check(made, SDL_GetError());
  Texture out(nullptr, Free{device, made});
  SDL_GPUTransferBufferCreateInfo t{};
  t.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, t.size = size;
  auto *truck = SDL_CreateGPUTransferBuffer(device, &t);
  void *room = truck ? SDL_MapGPUTransferBuffer(device, truck, false) : nullptr;
  auto *commands = room ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
  if (commands) {
    std::memcpy(room, pixels, size);
    SDL_UnmapGPUTransferBuffer(device, truck);
    auto *pass = SDL_BeginGPUCopyPass(commands);
    const SDL_GPUTextureTransferInfo from{truck, 0, Uint32(w), Uint32(h)};
    SDL_GPUTextureRegion to{};
    to.texture = made, to.w = i.width, to.h = i.height, to.d = 1;
    SDL_UploadToGPUTexture(pass, &from, &to, false);
    SDL_EndGPUCopyPass(pass);
    if (i.num_levels > 1)
      SDL_GenerateMipmapsForGPUTexture(commands, made);
    if (!SDL_SubmitGPUCommandBuffer(commands))
      commands = nullptr;
  }
  const std::string error = commands ? "" : SDL_GetError();
  SDL_ReleaseGPUTransferBuffer(device, truck);
  SDL_Texture *wrapped = nullptr;
  if (commands) {
    const auto props = SDL_CreateProperties();
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA32);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STATIC);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
    SDL_SetPointerProperty(props, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, made);
    wrapped = SDL_CreateTextureWithProperties(r, props);
    SDL_DestroyProperties(props);
  }
  if (!wrapped) {
    SDL_ReleaseGPUTexture(device, made);
    fail("imagem na placa: " + (error.empty() ? std::string(SDL_GetError()) : error));
  }
  out.reset(wrapped);
  return out;
}
Board::Texture Board::target(int w, int h, Kind kind) const {
  constexpr SDL_PixelFormat formats[] = {SDL_PIXELFORMAT_RGBA32, SDL_PIXELFORMAT_ABGR2101010, SDL_PIXELFORMAT_RGBA64_FLOAT};
  const auto props = SDL_CreateProperties();
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, formats[int(kind)]);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_TARGET);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
  // Sem isto, a SDL trata os formatos de mais bits como HDR e muda as cores.
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_COLORSPACE_NUMBER, SDL_COLORSPACE_SRGB);
  Texture out(SDL_CreateTextureWithProperties(r, props));
  SDL_DestroyProperties(props);
  check(out != nullptr, SDL_GetError());
  return out;
}
} // namespace adam
