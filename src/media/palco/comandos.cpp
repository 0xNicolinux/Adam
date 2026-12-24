#include "media/args.hpp"
#include "media/commands.hpp"
#include "palco.hpp"

// Comandos de draw.lua que montam o palco. Veja "Palco" em docs/api.md.
namespace adam {
struct StageCommands {
  // A escolha gráfica do jogador. Os níveis prontos moram em adam.video, a mesma função que o menu usa.
  static void detail(lua_State *l, Canvas &c) {
    if (const J now{c.video, c.level}; now != c.applied)
      c.applied = now;
    else
      return;
    lua_getglobal(l, "adam");
    lua_getfield(l, -1, "video");
    push(l, c.video);
    lua_pushinteger(l, c.level);
    lua_call(l, 2, 1);
    const int t = lua_gettop(l);
    auto level = [&](const char *name, int low, int high) { return std::clamp(int(field(l, t, name, float(high))), low, high); };
    auto on = [&](const char *name) { return field(l, t, name, true, [&](int i) { return bool(lua_toboolean(l, i)); }); };
    Stage::Detail d;
    d.scale = std::clamp(field(l, t, "scale", 1.f), .3f, 2.f);
    d.shadows = level("shadows", 0, 3), d.clouds = level("clouds", 1, 4), d.water = level("water", 0, 2);
    d.foliage = level("foliage", 0, 2), d.textures = level("textures", 0, 2);
    d.aa = level("aa", 0, 4), d.sharp = level("sharp", 0, 2);
    d.ao = on("ao"), d.blur = on("blur"), d.bloom = on("bloom"), d.rays = on("rays"), d.grain = on("grain");
    lua_pop(l, 2);
    c.stage->detail(d);
  }
  static Stage &on(lua_State *l) {
    auto &c = self(l);
    check(c.staging, "este comando só funciona dentro de stage(opções, função)");
    return *c.stage;
  }
  static float at(lua_State *l, int t, int i, float other) {
    lua_rawgeti(l, t, i);
    const float v = lua_isnil(l, -1) ? other : num(l, -1);
    lua_pop(l, 1);
    return v;
  }
  static Vec3 vec(lua_State *l, int t, const char *name, Vec3 other) { // {x, y, z}
    return field(l, t, name, other, [&](int i) {
      luaL_checktype(l, i, LUA_TTABLE);
      return Vec3{at(l, i, 1, other.x), at(l, i, 2, other.y), at(l, i, 3, other.z)};
    });
  }
  // Cor 0xRRGGBB em luz linear.
  static Vec3 linear(SDL_FColor c) {
    auto f = [](float v) { return v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f); };
    return {f(c.r), f(c.g), f(c.b)};
  }
  static Vec3 ink(lua_State *l, int t, const char *name, Vec3 other) {
    return field(l, t, name, other, [&](int i) {
      if (lua_istable(l, i))
        return Vec3{at(l, i, 1, 0), at(l, i, 2, 0), at(l, i, 3, 0)};
      return linear(rgb(l, i, 1));
    });
  }
  // Roda uma parte das opções, como fog={...}, se ela existir.
  template <class F> static void part(lua_State *l, int t, const char *name, F f) {
    if (lua_getfield(l, t, name) == LUA_TTABLE)
      f(lua_gettop(l));
    lua_pop(l, 1);
  }
  static int stage(lua_State *l) {
    auto &c = self(l);
    luaL_checktype(l, 1, LUA_TTABLE);
    luaL_checktype(l, 2, LUA_TFUNCTION);
    check(c.screen.stage, "stage precisa de \"screen\": {\"stage\": true} em scene.json");
    check(!c.staging, "stage não funciona dentro de outro stage");
    c.theStage();
    detail(l, c);
    Stage::Setup s;
    s.time = field(l, 1, "time", 0.f);
    part(l, 1, "camera", [&](int t) {
      s.eye = {field(l, t, "x", 0.f), field(l, t, "y", 0.f), field(l, t, "z", 40.f)};
      s.speed = {field(l, t, "vx", 0.f), field(l, t, "vy", 0.f), field(l, t, "vz", 0.f)};
      s.yaw = field(l, t, "yaw", 0.f), s.pitch = field(l, t, "pitch", 0.f), s.roll = field(l, t, "roll", 0.f);
      s.focal = std::clamp(field(l, t, "focal", 540.f), 20.f, 20000.f);
      part(l, t, "sight", [&](int q) {
        s.sight = {field(l, q, "x", 0.f), field(l, q, "y", 0.f), field(l, q, "z", 0.f)}, s.sightWide = field(l, q, "r", 4.f);
      });
      s.focusNear = field(l, t, "focus", 0.f), s.blur = field(l, t, "blur", 0.f);
      s.shutter = std::clamp(field(l, t, "shutter", .5f), 0.f, 1.f);
    });
    part(l, 1, "sun", [&](int t) {
      s.sun = vec(l, t, "dir", s.sun);
      s.sunColor = ink(l, t, "color", {1, 1, 1});
      const float k = field(l, t, "power", 3.f);
      s.sunColor = {s.sunColor.x * k, s.sunColor.y * k, s.sunColor.z * k};
      s.sunSize = field(l, t, "size", s.sunSize), s.sunDisc = field(l, t, "disc", 1.f);
      s.cloudShade = field(l, t, "clouds", 0.f), s.halo = field(l, t, "halo", 1.f);
      s.shadowNear = field(l, t, "near", s.shadowNear), s.shadowFar = field(l, t, "far", s.shadowFar);
      s.shadowAt = field(l, t, "at", s.shadowAt);
    });
    part(l, 1, "sky", [&](int t) {
      s.skyA = field(l, t, "a", ""), s.skyB = field(l, t, "b", "");
      s.skyMix = std::clamp(field(l, t, "mix", 0.f), 0.f, 1.f), s.skyPower = field(l, t, "power", 1.f);
      s.yawA = field(l, t, "yaw_a", 0.f), s.yawB = field(l, t, "yaw_b", 0.f);
      s.bounce = ink(l, t, "bounce", {});
    });
    part(l, 1, "fog", [&](int t) {
      s.fog = field(l, t, "density", 0.f), s.fogDrop = std::max(1e-5f, field(l, t, "drop", .01f));
      s.fogStart = field(l, t, "start", 0.f), s.fogMax = field(l, t, "max", 1.f);
      s.fogTint = ink(l, t, "tint", {1, 1, 1});
    });
    part(l, 1, "wind", [&](int t) { s.wind = {field(l, t, "x", 1.f), field(l, t, "z", 0.f), field(l, t, "power", .1f)}; });
    part(l, 1, "far", [&](int t) {
      s.farAt = std::max(0.f, field(l, t, "at", 5000.f)), s.farPatch = std::max(1.f, field(l, t, "patch", 1500.f));
      s.farA = ink(l, t, "land", {.10f, .12f, .05f}), s.farB = ink(l, t, "land2", s.farA), s.farRidge = ink(l, t, "ridge", s.farA);
      s.farHeight = std::max(1.f, field(l, t, "height", 600.f)), s.farSnow = field(l, t, "snow", 0.f), s.farWater = std::clamp(field(l, t, "water", 0.f), 0.f, 1.f);
      s.farRidges = s.farHeight > 1;
    });
    part(l, 1, "water", [&](int t) {
      s.water = true;
      s.level = field(l, t, "level", 0.f), s.waves = field(l, t, "waves", .3f);
      s.foam = field(l, t, "foam", 1.f), s.ripple = field(l, t, "rough", .06f);
      s.deep = ink(l, t, "color", s.deep), s.clear = vec(l, t, "absorb", s.clear);
    });
    part(l, 1, "clouds", [&](int t) {
      s.cloudBase = field(l, t, "base", 0.f), s.cloudTop = field(l, t, "top", 100.f);
      s.cover = field(l, t, "cover", .5f), s.dense = field(l, t, "density", .05f);
      s.cloudSize = std::max(.05f, field(l, t, "size", 1.f)), s.cloudTint = ink(l, t, "tint", {1, 1, 1});
    });
    part(l, 1, "look", [&](int t) {
      s.exposure = field(l, t, "exposure", 1.f), s.bloom = field(l, t, "bloom", s.bloom);
      s.rays = field(l, t, "rays", 0.f), s.grain = field(l, t, "grain", s.grain);
      s.vignette = field(l, t, "vignette", s.vignette), s.saturation = field(l, t, "saturation", 1.f);
      s.contrast = field(l, t, "contrast", 1.f), s.sharpen = field(l, t, "sharpen", .5f);
      s.shadowTint = vec(l, t, "shadows", {1, 1, 1}), s.lightTint = vec(l, t, "lights", {1, 1, 1});
      s.wet = std::clamp(field(l, t, "wet", 0.f), 0.f, 1.f), s.quality = field(l, t, "quality", 1.f);
    });
    s.dt = c.elapsed;
    c.stage->begin(s, c.live);
    c.staging = true;
    struct Undo {
      Canvas &c;
      ~Undo() { c.staging = false; }
    } const undo{c};
    lua_pushvalue(l, 2);
    lua_call(l, 0, 0);
    auto *before = SDL_GetRenderTarget(c.r);
    SDL_FlushRenderer(c.r);
    auto *image = c.stage->finish(int(std::lround(float(c.screen.w) * c.scale)), int(std::lround(float(c.screen.h) * c.scale)));
    SDL_SetRenderTarget(c.r, before);
    SDL_SetTextureBlendMode(image, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(image, SDL_SCALEMODE_LINEAR);
    const SDL_FRect all{0, 0, float(c.screen.w), float(c.screen.h)};
    SDL_RenderTexture(c.r, image, nullptr, &all);
    lua_pushinteger(l, c.stage->drawn);
    return 1;
  }
  // card(mapa, id, x,y,z [,{scale, angle, flip, tint, alpha, vx,vy,vz, spin, wind, glow, light, base, stripe, through, shadow, soft}])
  static int card(lua_State *l) {
    auto &s = on(l);
    const auto &f = s.figure(str(l, 1, 200), str(l, 2, 200));
    Stage::Card c{};
    const bool flip = field(l, 6, "flip", false, [&](int i) { return bool(lua_toboolean(l, i)); });
    c.at = {num(l, 3), num(l, 4), num(l, 5), field(l, 6, "angle", 0.f)};
    c.rect = {field(l, 6, "scale", 1.f), flip ? 1.f : 0.f, 0, 0};
    const auto t = ink(l, 6, "tint", {1, 1, 1});
    c.tint = {t.x, t.y, t.z, std::clamp(field(l, 6, "alpha", 1.f), 0.f, 1.f)};
    const float dt = self(l).elapsed;
    c.vel = {field(l, 6, "vx", 0.f) * dt, field(l, 6, "vy", 0.f) * dt, field(l, 6, "vz", 0.f) * dt, field(l, 6, "spin", 0.f) * dt};
    const bool shadow = field(l, 6, "shadow", true, [&](int i) { return bool(lua_toboolean(l, i)); });
    // light: a imagem já vem iluminada e só é multiplicada por esse valor.
    const float light = field(l, 6, "light", 0.f);
    c.kind = {field(l, 6, "wind", 0.f), 0, light > 0 ? -light : std::max(field(l, 6, "glow", 0.f), 0.f), shadow && light <= 0 ? 0.f : .25f};
    // soft: borda que se desfaz, como fumaça; a figura não entra na profundidade antes da cor.
    if (field(l, 6, "soft", false, [&](int i) { return bool(lua_toboolean(l, i)); }))
      c.kind.w = .4f;
    if (lua_istable(l, 6) && lua_getfield(l, 6, "base") != LUA_TNIL) {
      const auto b = ink(l, 6, "base", {1, 1, 1}), q = ink(l, 6, "stripe", {1, 1, 1});
      c.base = {b.x, b.y, b.z, 1}, c.stripe = {q.x, q.y, q.z, 0};
      // coat = {finish=, design=, roll=}: tudo num número só; veja coat() em cartao.frag.
      if (lua_getfield(l, 6, "coat"); lua_istable(l, -1)) {
        const int t_ = lua_gettop(l);
        auto pick = [&](const char *name, std::initializer_list<const char *> all) {
          const std::string want = field(l, t_, name, "");
          int n = 0;
          for (const auto *one : all) {
            if (want == one)
              return n;
            ++n;
          }
          check(want.empty(), std::string("card: coat.") + name + " desconhecido: " + want);
          return 0;
        };
        const int finish = pick("finish", {"satin", "matte", "gloss", "metal", "chrome", "rust", "pearl"});
        const int design = pick("design", {"plain", "camo", "check", "flame", "stars", "stripes", "fade"});
        const float turn = field(l, t_, "roll", 0.f) / 6.2831853f;
        c.base.w = 1.002f + float(finish + 8 * design) + (turn - std::floor(turn)) * .99f;
      }
    }
    c.stripe.w = field(l, 6, "through", 0.f);
    if (c.tint.w > 0 && c.rect.x > 0)
      s.card(f, c);
    return 0;
  }
  // puff(x,y,z, raio, cor [,alfa [,brilho [,raio vertical [,semente [,vx,vy]]]]]): fumaça iluminada ou, com brilho, luz que soma
  static int puff(lua_State *l) {
    Stage::Card c{};
    const float r = num(l, 4), ry = num(l, 8, r);
    const auto t = linear(rgb(l, 5, 1));
    c.at = {num(l, 1), num(l, 2), num(l, 3), 0};
    c.rect = {-r, -ry, 2 * r, 2 * ry};
    c.uv = {0, 0, 1, 1};
    c.tint = {t.x, t.y, t.z, std::clamp(num(l, 6, 1), 0.f, 1.f)};
    c.kind = {0, 0, num(l, 7, 0), 1};
    c.base.w = num(l, 9, 0); // semente do desenho da fumaça
    c.vel = {num(l, 10, 0) * self(l).elapsed, num(l, 11, 0) * self(l).elapsed, 0, 0};
    if (r > 0 && c.tint.w > 0)
      on(l).plain(c);
    return 0;
  }
  // streak(x1,y1,z1, x2,y2,z2, largura, cor [,alfa [,brilho [,largura no fim [,vx,vy]]]])
  static int streak(lua_State *l) {
    Stage::Card c{};
    const auto t = linear(rgb(l, 8, 1));
    c.at = {num(l, 1), num(l, 2), num(l, 3), 0};
    c.vel = {num(l, 4), num(l, 5), num(l, 6), 0};
    c.rect = {num(l, 7) / 2, num(l, 11, num(l, 7)) / 2, 0, num(l, 7)};
    c.uv = {0, 0, 1, 1};
    c.tint = {t.x, t.y, t.z, std::clamp(num(l, 9, 1), 0.f, 1.f)};
    c.kind = {num(l, 12, 0) * self(l).elapsed, num(l, 13, 0) * self(l).elapsed, num(l, 10, 1), 2};
    if (c.tint.w > 0)
      on(l).plain(c);
    return 0;
  }
  // vortex(x,y,z, altura, raio, cor [,{top, skirt, lean_x, lean_z, spin, density, alpha, seed, vx, vz}]): coluna de fumaça que gira
  static int vortex(lua_State *l) {
    Stage::Card c{};
    const float h = num(l, 4), r = num(l, 5), top = field(l, 7, "top", r * 2), skirt = field(l, 7, "skirt", r * 2.5f);
    const auto t = linear(rgb(l, 6, 1));
    c.at = {num(l, 1), num(l, 2), num(l, 3), field(l, 7, "seed", 0.f)};
    // Largura do volume: a parte mais larga, com folga para o balanço e para a borda irregular.
    c.rect = {0, 0, 2 * std::max(skirt, std::max(r, top) * 2.3f), h};
    c.uv = {h, r, top, skirt};
    c.tint = {t.x, t.y, t.z, std::clamp(field(l, 7, "alpha", 1.f), 0.f, 1.f)};
    c.vel = {field(l, 7, "vx", 0.f) * self(l).elapsed, 0, field(l, 7, "vz", 0.f) * self(l).elapsed, 0};
    c.base = {field(l, 7, "lean_x", 0.f), field(l, 7, "lean_z", 0.f), field(l, 7, "spin", .25f), field(l, 7, "density", .25f)};
    c.kind = {0, 0, 0, 3};
    if (h > 0 && r > 0 && c.tint.w > 0)
      on(l).plain(c);
    return 0;
  }
  // static(chave, função): figuras que não mudam, montadas uma vez
  static int still(lua_State *l) {
    auto &s = on(l);
    const auto key = str(l, 1, 96);
    if (s.hasBatch(key))
      return 0;
    luaL_checktype(l, 2, LUA_TFUNCTION);
    s.openBatch(key);
    struct Undo {
      Stage &s;
      ~Undo() { s.closeBatch(); }
    } const undo{s};
    lua_pushvalue(l, 2);
    lua_call(l, 0, 0);
    return 0;
  }
  static std::vector<float> list(lua_State *l, int i) {
    luaL_checktype(l, i, LUA_TTABLE);
    std::vector<float> out(size_t(lua_rawlen(l, i)));
    for (size_t k = 0; k < out.size(); ++k)
      out[k] = at(l, i, int(k + 1), 0);
    return out;
  }
  // terrain(chave, função): a função devolve {x, z, h, weights, layers, size}, só na primeira vez
  static int terrain(lua_State *l) {
    auto &s = on(l);
    luaL_checktype(l, 2, LUA_TFUNCTION);
    s.ground(str(l, 1, 96), [&] {
      Stage::Ground g;
      lua_pushvalue(l, 2);
      lua_call(l, 0, 1);
      const int t = lua_gettop(l);
      luaL_checktype(l, t, LUA_TTABLE);
      auto get = [&](const char *name) {
        lua_getfield(l, t, name);
        auto v = list(l, lua_gettop(l));
        lua_pop(l, 1);
        return v;
      };
      g.x = get("x"), g.z = get("z"), g.h = get("h"), g.size = get("size");
      lua_getfield(l, t, "layers");
      lua_getfield(l, t, "weights");
      const int names = t + 1, weights = t + 2;
      luaL_checktype(l, names, LUA_TTABLE);
      luaL_checktype(l, weights, LUA_TTABLE);
      for (int i = 1, n = int(lua_rawlen(l, names)); i <= n; ++i) {
        lua_rawgeti(l, names, i);
        g.layers.push_back(str(l, -1, 200));
        lua_rawgeti(l, weights, i);
        g.weight.push_back(list(l, lua_gettop(l)));
        lua_pop(l, 2);
      }
      lua_pop(l, 3);
      return g;
    });
    return 0;
  }
  // chunk(nome): um .bloco de assets/, com chão e figuras; veja o formato em docs/api.md
  static int chunk(lua_State *l) {
    on(l).chunk(str(l, 1, 200));
    return 0;
  }
  // adam.auto_level(): o nível a que o automático chegou, para o menu de opções
  static int level(lua_State *l) {
    lua_pushinteger(l, self(l).level);
    return 1;
  }
  // solid(nome): um .malha de assets/, com a matéria do chão
  static int solid(lua_State *l) {
    on(l).solid(str(l, 1, 200));
    return 0;
  }
  // preload(nome [,"terrain"|"image"]): começa a ler um arquivo do palco ou uma imagem comum antes da hora
  static int preload(lua_State *l) {
    const std::string kind = lua_isnoneornil(l, 2) ? "" : std::string(str(l, 2, 20));
    if (kind == "image")
      self(l).prefetch(std::string(str(l, 1, 200)));
    else
      on(l).preload(str(l, 1, 200), kind == "terrain");
    return 0;
  }
};

void bindStage(lua_State *l, Canvas &canvas) {
  constexpr luaL_Reg commands[] = {{"stage", guard<StageCommands::stage>},
                                   {"card", guard<StageCommands::card>},
                                   {"puff", guard<StageCommands::puff>},
                                   {"streak", guard<StageCommands::streak>},
                                   {"vortex", guard<StageCommands::vortex>},
                                   {"static", guard<StageCommands::still>},
                                   {"terrain", guard<StageCommands::terrain>},
                                   {"chunk", guard<StageCommands::chunk>},
                                   {"solid", guard<StageCommands::solid>},
                                   {"preload", guard<StageCommands::preload>},
                                   {nullptr, nullptr}};
  lua_pushglobaltable(l);
  lua_pushlightuserdata(l, &canvas);
  luaL_setfuncs(l, commands, 1);
  lua_getglobal(l, "adam");
  lua_pushlightuserdata(l, &canvas);
  lua_pushcclosure(l, guard<StageCommands::level>, 1);
  lua_setfield(l, -2, "auto_level");
  lua_pop(l, 2);
}
} // namespace adam
