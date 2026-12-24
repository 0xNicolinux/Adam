// Shaders e pipelines: a lista completa, montada de uma vez ao abrir.
#include "interno.hpp"
#include "shaders.hpp"

namespace adam {
SDL_GPUShader *Stage::Impl::shader(const std::string &name, int samplers, int buffers, int uniforms) {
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
const std::map<std::string, Stage::Impl::Recipe> &Stage::Impl::recipes() {
  static const auto all = [] {
    const Part sheet{"cartao.vert", 0, 3, 2}, grid{"terreno.vert", 0, 0, 2}, screen{"tela.vert"};
    const Part figure{"cartao.frag", 10, 2, 1}, soil{"terreno.frag", 8, 0, 2}, sky{"ceu.frag", 5, 0, 2}, none{"nada.frag"}, ajar{"aberto.frag", 0, 0, 1};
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
        {"agua", {{"agua.vert", 0, 0, 2}, {"agua.frag", 7, 0, 1}, with(scene, [](Shape_ &s) { s.blend = s.write = true; })}},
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
    full("nuvens", hdr, 5, 1), full("funde", hdr, 2, 1, true), full("temporal", hdr, 5, 2), full("ajusta", hdr, 1, 2);
    full("aperta", hdr, 1, 0), full("rapida", hdr, 1, 1), full("borda", SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, 1, 1);
    full("peso", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 3, 1), full("mescla", hdr, 2, 1);
    full("ladrilho", SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, 1, 1), full("movimento", hdr, 4, 2);
    full("desce", hdr, 1, 1), full("sobe", hdr, 1, 1, true), full("final", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 3, 2);
    return m;
  }();
  return all;
}
SDL_GPUGraphicsPipeline *Stage::Impl::pipe(const std::string &key) {
  if (const auto it = pipes.find(key); it != pipes.end())
    return it->second;
  const auto &how = recipes().at(key);
  for (const auto *p : {&how.vert, &how.frag})
    shader(p->name, p->samplers, p->buffers, p->uniforms);
  return pipes[key] = build(key, how);
}
void Stage::Impl::warm(const std::function<void(float)> &progress) {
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
SDL_GPUGraphicsPipeline *Stage::Impl::build(const std::string &key, const Recipe &how) const {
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
void Stage::Impl::full(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const std::string &name, const std::vector<SDL_GPUTextureSamplerBinding> &in, int frame, const void *extra, Uint32 size) {
  SDL_BindGPUGraphicsPipeline(pass, pipe(name));
  if (!in.empty())
    SDL_BindGPUFragmentSamplers(pass, 0, in.data(), Uint32(in.size()));
  if (size)
    SDL_PushGPUFragmentUniformData(cmd, Uint32(frame), extra, size);
  SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
}
} // namespace adam
