// Alvos do tamanho da tela, câmera, mapas de sombra e o bloco de dados do quadro.
#include "interno.hpp"

namespace adam {
void Stage::Impl::dropTargets() {
  for (auto **t : {&depth, &linear[0], &linear[1], &ao, &aoSoft, &mirror, &mirrorDepth, &color, &motion, &clouds, &history[0], &history[1], &tiles, &sharp, &flat, &smooth, &fitted, &edges, &weights})
    SDL_ReleaseGPUTexture(gpu, *t), *t = nullptr;
  for (auto *t : bloom)
    SDL_ReleaseGPUTexture(gpu, t);
  bloom.clear();
  if (out)
    SDL_DestroyTexture(out), out = nullptr;
}
void Stage::Impl::targets(int nw, int nh, float quality) {
  const int iw = std::max(16, int(std::lround(float(nw) * quality))), ih = std::max(16, int(std::lround(float(nh) * quality)));
  if (out && outW == nw && outH == nh && w == iw && h == ih)
    return;
  dropTargets();
  outW = nw, outH = nh, w = iw, h = ih;
  fresh = true;
  constexpr Uint32 use = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, deep = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
  depth = texture(depthFormat, w, h, deep);
  for (auto *&t : linear) // a do quadro anterior diz ao temporal o que acabou de aparecer
    t = texture(SDL_GPU_TEXTUREFORMAT_R32_FLOAT, w, h, use);
  ao = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, w, h, use), aoSoft = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, w, h, use);
  const int m = much.water >= 2 ? 2 : 4, c = much.clouds >= 2 ? 2 : 4; // reflexo e nuvens em fração da cena
  mirror = texture(hdr, w / m, h / m, use), mirrorDepth = texture(depthFormat, w / m, h / m, deep);
  color = texture(hdr, w, h, use), motion = texture(hdr, w, h, use);
  clouds = texture(hdr, w / c, h / c, use);
  pastW = much.aa >= 3 ? std::max(w, outW) : w, pastH = much.aa >= 3 ? std::max(h, outH) : h;
  history[0] = texture(hdr, pastW, pastH, use), history[1] = texture(hdr, pastW, pastH, use);
  if (pastW != outW || pastH != outH)
    fitted = texture(hdr, outW, outH, use);
  // Daqui em diante tudo é do tamanho da saída.
  tiles = texture(SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, std::max(1, outW / 20), std::max(1, outH / 20), use);
  sharp = texture(hdr, outW, outH, use);
  if (much.aa == 1 || much.aa == 2 || much.aa == 4)
    flat = texture(hdr, w, h, use);
  if (much.aa == 2 || much.aa == 4)
    smooth = texture(hdr, w, h, use), edges = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, w, h, use), weights = texture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, w, h, use);
  for (int n = 1; n <= 7 && (outH >> n) > 3; ++n)
    bloom.push_back(texture(hdr, std::max(1, outW >> n), std::max(1, outH >> n), use));
  out = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, nw, nh);
  check(out, SDL_GetError());
}
Mat4 Stage::Impl::projection(const Setup &s, float jx, float jy, float aspect) const {
  const float fx = s.focal / (halfW()), fy = s.focal / (halfH());
  const Vec3 right{std::cos(s.yaw), 0, std::sin(s.yaw)}, ahead{std::sin(s.yaw), 0, -std::cos(s.yaw)};
  const float shift = -fy * std::tan(s.pitch), c = std::cos(s.roll), n = std::sin(s.roll);
  // x' = x c − y n / aspecto; y' = x n aspecto + y c
  Vec4 x{right.x * fx, 0, right.z * fx, 0}, y{ahead.x * shift, fy, ahead.z * shift, 0};
  Vec4 a{x.x * c - y.x * n / aspect + ahead.x * jx, -y.y * n / aspect, x.z * c - y.z * n / aspect + ahead.z * jx, 0};
  Vec4 b{x.x * n * aspect + y.x * c + ahead.x * jy, y.y * c, x.z * n * aspect + y.z * c + ahead.z * jy, 0};
  return rows(a, b, {0, 0, 0, near_}, {ahead.x, 0, ahead.z, 0});
}
Mat4 Stage::Impl::sunMatrix(float size, float at) const {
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
FrameData Stage::Impl::frame(float jx, float jy, int index) {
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
  // Cena menor que a saída: as texturas precisam do detalhe do tamanho final, que o temporal reconstrói.
  constexpr float look[]{0, 0, 8, 12};
  const bool melts = much.aa >= 3;
  f.jitter = {jx, -jy, melts ? std::min(0.f, std::log2(float(w) / float(outW))) : .6f, look[much.shadows]};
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
} // namespace adam
