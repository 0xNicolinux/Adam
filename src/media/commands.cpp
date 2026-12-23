#include "commands.hpp"
#include "args.hpp"

namespace adam {
struct Commands {
  // Roda a função do índice i com outra posição e devolve tudo como estava.
  static void inside(lua_State *l, int i, Canvas::Pose pose) {
    auto &c = self(l);
    luaL_checktype(l, i, LUA_TFUNCTION);
    check(c.depth < 32, "transform: mais de 32 níveis");
    check(pose.zoom > 1e-4f && pose.zoom <= 1024, "a escala precisa ser maior que zero");
    const Restore<Canvas::Pose> oldPose(c.pose);
    const Restore<Canvas::Blend> oldMode(c.mode);
    const Restore<int> oldDepth(c.depth);
    c.pose = pose;
    ++c.depth;
    lua_pushvalue(l, i);
    lua_call(l, 0, 0);
  }

  // box(x,y,w,h, tinta [,alfa]). Sem borda suavizada: peças vizinhas não mostram emenda.
  static int box(lua_State *l) {
    const Points p = roundBox(num(l, 1), num(l, 2), num(l, 3), num(l, 4), 0, 1);
    self(l).mesh(fill(p, paint(l, 5, num(l, 6, 1)), 0));
    return 0;
  }
  // circle(x,y,raio, tinta [,alfa])
  static int circle(lua_State *l) {
    auto &c = self(l);
    c.mesh(fill(adam::circle(num(l, 1), num(l, 2), num(l, 3), c.detail()),
                paint(l, 4, num(l, 5, 1)), c.fringe()));
    return 0;
  }
  // ring(x,y,raio, cor [,largura [,alfa]])
  static int ring(lua_State *l) {
    auto &c = self(l);
    c.mesh(stroke(adam::circle(num(l, 1), num(l, 2), num(l, 3), c.detail()), true,
                  num(l, 5, 1), rgb(l, 4, num(l, 6, 1)), c.fringe()));
    return 0;
  }
  // line(x1,y1,x2,y2, cor [,largura [,alfa]])
  static int line(lua_State *l) {
    auto &c = self(l);
    c.mesh(stroke({{num(l, 1), num(l, 2)}, {num(l, 3), num(l, 4)}}, false, num(l, 6, 1),
                  rgb(l, 5, num(l, 7, 1)), c.fringe()));
    return 0;
  }
  // polygon(pontos, tinta [,alfa])
  static int polygon(lua_State *l) {
    auto &c = self(l);
    c.mesh(fill(points(l, 1), paint(l, 2, num(l, 3, 1)), c.fringe()));
    return 0;
  }
  // outline(pontos, cor [,largura [,alfa [,aberto]]])
  static int outline(lua_State *l) {
    auto &c = self(l);
    c.mesh(stroke(points(l, 1), !lua_toboolean(l, 5), num(l, 3, 1), rgb(l, 2, num(l, 4, 1)),
                  c.fringe()));
    return 0;
  }
  // round_box(x,y,w,h,raio, tinta [,alfa])
  static int roundFill(lua_State *l) {
    auto &c = self(l);
    c.mesh(fill(roundBox(num(l, 1), num(l, 2), num(l, 3), num(l, 4), num(l, 5), c.detail()),
                paint(l, 6, num(l, 7, 1)), c.fringe()));
    return 0;
  }
  // round_frame(x,y,w,h,raio, cor [,largura [,alfa]])
  static int roundFrame(lua_State *l) {
    auto &c = self(l);
    c.mesh(stroke(roundBox(num(l, 1), num(l, 2), num(l, 3), num(l, 4), num(l, 5), c.detail()),
                  true, num(l, 7, 1), rgb(l, 6, num(l, 8, 1)), c.fringe()));
    return 0;
  }
  // gradient(x,y,w,h, de, para [,ângulo [,alfa]])
  static int gradient(lua_State *l) {
    const float alpha = num(l, 8, 1);
    const Paint p{rgb(l, 5, alpha), rgb(l, 6, alpha), num(l, 7, 90)};
    self(l).mesh(fill(roundBox(num(l, 1), num(l, 2), num(l, 3), num(l, 4), 0, 1), p, 0));
    return 0;
  }
  // triangles({x,y,cor, ...} [,alfa]): lote com uma cor por vértice
  static int triangles(lua_State *l) {
    luaL_checktype(l, 1, LUA_TTABLE);
    lua_settop(l, 2);
    const int count = int(lua_rawlen(l, 1));
    if (count % 9 || count > 90000)
      luaL_argerror(l, 1, "cada triângulo tem 9 números: x,y,cor por vértice (até 10 mil)");
    const float alpha = num(l, 2, 1);
    Mesh m;
    m.vertices.reserve(size_t(count / 3));
    m.index.reserve(size_t(count / 3));
    for (int i = 0; i < count; i += 3) {
      for (int j = 1; j <= 3; ++j)
        lua_rawgeti(l, 1, i + j);
      m.vertices.push_back({{num(l, -3), num(l, -2)}, rgb(l, lua_gettop(l), alpha), {}});
      m.index.push_back(i / 3);
      lua_pop(l, 3);
    }
    self(l).mesh(m);
    return 0;
  }
  // text(x,y,texto,cor [,tamanho ou opções])
  static int text(lua_State *l) {
    auto s = style(l, 5);
    s.size *= self(l).reading;
    const int valign =
        choice(field(l, 5, "valign", "top"), {"top", "middle", "bottom", "baseline"});
    self(l).text(num(l, 1), num(l, 2), str(l, 3, 8192),
                 rgb(l, 4, field(l, 5, "alpha", 1.f)), s, valign);
    return 0;
  }
  // measure(texto [,tamanho ou opções]) -> largura, altura
  static int measure(lua_State *l) {
    auto &c = self(l);
    const float k = c.textScale();
    auto s = style(l, 2);
    s.size *= k * c.reading;
    s.wrap = int(std::lround(float(s.wrap) * k));
    const auto m = c.now->fonts.measure(s, str(l, 1, 8192));
    lua_pushnumber(l, double(float(m.width) / k));
    lua_pushnumber(l, double(float(m.height) / k));
    return 2;
  }
  static std::vector<std::pair<Uint32, Uint32>> palette(lua_State *l, int i) {
    luaL_checktype(l, i, LUA_TTABLE);
    const int n = int(lua_rawlen(l, i));
    check(n <= 256, "image: palette tem mais de 256 trocas");
    std::vector<std::pair<Uint32, Uint32>> out;
    for (int k = 1; k <= n; ++k) {
      lua_rawgeti(l, i, k);
      check(lua_istable(l, -1) && lua_rawlen(l, -1) == 2,
            "image: palette é uma lista de trocas {{de, para}, ...}");
      lua_rawgeti(l, -1, 1);
      lua_rawgeti(l, -2, 2);
      out.emplace_back(Uint32(luaL_checkinteger(l, -2)) & 0xffffff,
                       Uint32(luaL_checkinteger(l, -1)) & 0xffffff);
      lua_pop(l, 3);
    }
    return out;
  }
  // image(nome, x,y [,w,h [,{alpha,tint,angle,flip,src={x,y,w,h},filter,flash,flash_color}]])
  static int image(lua_State *l) {
    auto &c = self(l);
    auto name = str(l, 1, 200);
    // palette troca cores exatas: {{de, para}, ...}
    std::vector<std::pair<Uint32, Uint32>> swaps;
    if (lua_istable(l, 6) && lua_getfield(l, 6, "palette") != LUA_TNIL)
      swaps = palette(l, lua_gettop(l));
    const auto &img = c.image(name, false, swaps);
    Canvas::Quad q;
    q.source = {0, 0, img.w, img.h};
    if (lua_istable(l, 6) && lua_getfield(l, 6, "src") != LUA_TNIL) {
      const int src = lua_gettop(l);
      luaL_checktype(l, src, LUA_TTABLE);
      float *fields[] = {&q.source.x, &q.source.y, &q.source.w, &q.source.h};
      for (int k = 0; k < 4; ++k) {
        if (lua_rawlen(l, src))
          lua_rawgeti(l, src, k + 1);
        else
          lua_getfield(l, src, std::string(1, "xywh"[k]).c_str());
        *fields[k] = num(l, -1);
        lua_pop(l, 1);
      }
      check(q.source.w > 0 && q.source.h > 0, "image: src precisa de largura e altura");
    }
    const float ratio = q.source.w / q.source.h;
    const bool w = !lua_isnoneornil(l, 4), h = !lua_isnoneornil(l, 5);
    q.area = {num(l, 2), num(l, 3), w ? num(l, 4) : h ? num(l, 5) * ratio : q.source.w, 0};
    q.area.h = h ? num(l, 5) : q.area.w / ratio;
    q.color = tint(l, 6, "tint", {1, 1, 1, std::clamp(field(l, 6, "alpha", 1.f), 0.f, 1.f)});
    q.angle = field(l, 6, "angle", 0.f);
    q.flip = field(l, 6, "flip", false, [&](int i) { return bool(lua_toboolean(l, i)); });
    q.nearest = choice(field(l, 6, "filter", c.screen.pixel ? "nearest" : "linear"),
                       {"linear", "nearest"});
    const float flash = std::clamp(field(l, 6, "flash", 0.f), 0.f, 1.f);
    if (flash < 1)
      c.quad(img, q);
    // flash (0 a 1) cobre a imagem com uma cor, respeitando o recorte dela.
    if (flash > 0) {
      const float alpha = q.color.a;
      q.color = tint(l, 6, "flash_color", {1, 1, 1, 1});
      q.color.a = alpha * flash;
      c.quad(c.image(name, true), q);
    }
    return 0;
  }
  static int imageSize(lua_State *l) {
    const auto &img = self(l).image(str(l, 1, 200));
    lua_pushinteger(l, lua_Integer(img.w));
    lua_pushinteger(l, lua_Integer(img.h));
    return 2;
  }
  static int screen(lua_State *l) {
    lua_pushinteger(l, self(l).screen.w);
    lua_pushinteger(l, self(l).screen.h);
    return 2;
  }
  // blend("normal" | "add" | "multiply")
  static int blend(lua_State *l) {
    self(l).mode = Canvas::Blend(choice(lua_isnoneornil(l, 1) ? "normal" : str(l, 1, 20),
                                {"normal", "add", "multiply"}));
    return 0;
  }
  // transform(x,y,graus,escala,função)
  static int transform(lua_State *l) {
    inside(l, 5, self(l).pose.then(num(l, 1), num(l, 2), num(l, 3), num(l, 4)));
    return 0;
  }
  // camera(cam, função [,profundidade]): coordenadas do mundo, como adam.project.
  // Profundidade 1 é o plano do jogo; menor fica longe e anda menos, maior fica na frente.
  static int camera(lua_State *l) {
    auto &c = self(l);
    luaL_checktype(l, 1, LUA_TTABLE);
    const float zoom = field(l, 1, "zoom", 1.f), near = num(l, 3, 1);
    const float w = field(l, 1, "w", float(c.screen.w)), h = field(l, 1, "h", float(c.screen.h));
    inside(l, 2,
           c.pose.then(w / 2 - field(l, 1, "x", 0.f) * near * zoom,
                       h / 2 - field(l, 1, "y", 0.f) * near * zoom, 0, zoom));
    return 0;
  }
  // clip(x,y,w,h,função): só aparece o que cair dentro do retângulo
  static int clip(lua_State *l) {
    auto &c = self(l);
    luaL_checktype(l, 5, LUA_TFUNCTION);
    check(std::remainder(c.pose.angle, 360.f) == 0, "clip não funciona dentro de um giro");
    const auto a = c.pose.apply({num(l, 1), num(l, 2)}),
               b = c.pose.apply({num(l, 1) + num(l, 3), num(l, 2) + num(l, 4)});
    SDL_Rect area{int(std::lround(a.x)), int(std::lround(a.y)), 0, 0};
    area.w = std::max(0, int(std::lround(b.x)) - area.x);
    area.h = std::max(0, int(std::lround(b.y)) - area.y);
    if (c.clip && !SDL_GetRectIntersection(&*c.clip, &area, &area))
      area = {0, 0, 0, 0};
    if (area.w <= 0 || area.h <= 0)
      return 0;
    struct Undo {
      Canvas &c;
      std::optional<SDL_Rect> before;
      ~Undo() {
        c.clip = before;
        SDL_SetRenderClipRect(c.r, before ? &*before : nullptr);
      }
    } const undo{c, c.clip};
    c.clip = area;
    SDL_SetRenderClipRect(c.r, &area);
    lua_pushvalue(l, 5);
    lua_call(l, 0, 0);
    return 0;
  }
  // backdrop(id, função): fundo parado, desenhado uma vez e reaproveitado
  static int backdrop(lua_State *l) {
    auto &c = self(l);
    check(!c.caching && !c.depth && !c.clip && !c.layers,
          "backdrop não funciona dentro de outro backdrop, layer, transform, camera ou clip");
    const auto key = str(l, 1, 96);
    auto found = c.now->backdrops.find(key);
    if (found == c.now->backdrops.end()) {
      luaL_checktype(l, 2, LUA_TFUNCTION);
      check(c.now->backdrops.size() < 12, "backdrop: mais de 12 fundos guardados");
      Canvas::Image image;
      image.w = std::round(float(c.screen.w) * c.scale);
      image.h = std::round(float(c.screen.h) * c.scale);
      image.texture.reset(SDL_CreateTexture(c.r, SDL_PIXELFORMAT_RGBA32,
                                            SDL_TEXTUREACCESS_TARGET, int(image.w),
                                            int(image.h)));
      check(image.texture && SDL_SetRenderTarget(c.r, image.texture.get()), SDL_GetError());
      SDL_SetRenderScale(c.r, c.scale, c.scale);
      SDL_SetRenderDrawColor(c.r, 0, 0, 0, 255);
      SDL_RenderClear(c.r);
      struct Undo {
        Canvas &c;
        Canvas::Blend mode;
        ~Undo() {
          c.caching = false;
          c.mode = mode;
          SDL_SetRenderTarget(c.r, nullptr);
        }
      } const undo{c, c.mode};
      c.caching = true;
      c.mode = Canvas::Blend::normal;
      lua_pushvalue(l, 2);
      lua_call(l, 0, 0);
      found = c.now->backdrops.emplace(key, std::move(image)).first;
    }
    auto *t = found->second.texture.get();
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
    const SDL_FRect all{0, 0, float(c.screen.w), float(c.screen.h)};
    SDL_RenderTexture(c.r, t, nullptr, &all);
    return 0;
  }
};

void bindCommands(lua_State *l, Canvas &canvas) {
  constexpr luaL_Reg commands[] = {
      {"box", guard<Commands::box>},
      {"circle", guard<Commands::circle>},
      {"ring", guard<Commands::ring>},
      {"line", guard<Commands::line>},
      {"polygon", guard<Commands::polygon>},
      {"outline", guard<Commands::outline>},
      {"round_box", guard<Commands::roundFill>},
      {"round_frame", guard<Commands::roundFrame>},
      {"gradient", guard<Commands::gradient>},
      {"triangles", guard<Commands::triangles>},
      {"text", guard<Commands::text>},
      {"measure", guard<Commands::measure>},
      {"image", guard<Commands::image>},
      {"image_size", guard<Commands::imageSize>},
      {"screen", guard<Commands::screen>},
      {"blend", guard<Commands::blend>},
      {"transform", guard<Commands::transform>},
      {"camera", guard<Commands::camera>},
      {"clip", guard<Commands::clip>},
      {"backdrop", guard<Commands::backdrop>},
      {nullptr, nullptr}};
  lua_pushglobaltable(l);
  lua_pushlightuserdata(l, &canvas);
  luaL_setfuncs(l, commands, 1);
  lua_pop(l, 1);
  bindEffects(l, canvas);
  bindStage(l, canvas);
}
} // namespace adam
