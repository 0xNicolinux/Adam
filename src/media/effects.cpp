#include "args.hpp"
#include "commands.hpp"
#include <numbers>

// Efeitos prontos. A captura sem janela passa pelos mesmos shaders da janela (src/media/tela).
namespace adam {
struct Effects {
  // Desenha a função do índice i num alvo próprio, com a posição e o recorte atuais.
  static Canvas::Image paint(lua_State *l, int i, SDL_FColor clear, Canvas::Blend mode,
                             Board::Kind kind = Board::Kind::thin) {
    auto &c = self(l);
    luaL_checktype(l, i, LUA_TFUNCTION);
    check(c.layers < 8, "layer: mais de 8 níveis");
    auto target = c.borrow(0, kind);
    struct Undo {
      Canvas &c;
      SDL_Texture *before;
      Canvas::Blend mode;
      Canvas::Pose pose;
      int depth;
      ~Undo() {
        --c.layers;
        c.mode = mode, c.pose = pose, c.depth = depth;
        SDL_SetRenderTarget(c.r, before);
      }
    } const undo{c, SDL_GetRenderTarget(c.r), c.mode, c.pose, c.depth};
    ++c.layers;
    check(SDL_SetRenderTarget(c.r, target.texture.get()), SDL_GetError());
    SDL_SetRenderScale(c.r, c.scale, c.scale);
    SDL_SetRenderClipRect(c.r, nullptr);
    SDL_SetRenderDrawColorFloat(c.r, clear.r, clear.g, clear.b, clear.a);
    SDL_RenderClear(c.r);
    SDL_SetRenderClipRect(c.r, c.clip ? &*c.clip : nullptr);
    c.mode = mode;
    lua_pushvalue(l, i);
    lua_call(l, 0, 0);
    return target;
  }
  static void copy(Canvas &c, SDL_Texture *from, const Canvas::Image &to) {
    check(SDL_SetRenderTarget(c.r, to.texture.get()), SDL_GetError());
    SDL_SetRenderScale(c.r, 1, 1);
    SDL_SetRenderClipRect(c.r, nullptr);
    SDL_SetTextureBlendMode(from, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(from, SDL_SCALEMODE_LINEAR);
    SDL_SetTextureColorModFloat(from, 1, 1, 1);
    SDL_SetTextureAlphaModFloat(from, 1);
    const SDL_FRect all{0, 0, to.w, to.h};
    SDL_RenderTexture(c.r, from, nullptr, &all);
  }
  // Gaussiano de verdade: um raio que cresce aos poucos não dá saltos. Os grandes são feitos numa cópia reduzida,
  // com o que a redução e a ampliação já borram descontado da conta.
  static bool blur(Canvas &c, Canvas::Image &image, float radius) {
    const float pixels = radius * c.scale;
    if (pixels < .5f)
      return false;
    constexpr auto light = Board::Kind::light;
    auto *before = SDL_GetRenderTarget(c.r);
    const float sigma = .55f * pixels;
    const int level = std::clamp(int(std::floor(std::log2(sigma / 2))), 0, 7);
    std::vector<Canvas::Image> chain;
    c.board->use("limita");
    for (int n = 1; n <= level; ++n) {
      chain.push_back(c.borrow(n, light));
      copy(c, n == 1 ? image.texture.get() : chain[size_t(n - 2)].texture.get(), chain.back());
    }
    const float area = float(1 << (2 * level));
    const float left = level ? sigma * sigma / area - (1 - 1 / area) / 12 - 1.f / 3 : sigma * sigma;
    auto wide = c.borrow(level, light), tall = c.borrow(level, light);
    c.board->blur(1, 0, std::sqrt(left));
    copy(c, level ? chain.back().texture.get() : image.texture.get(), wide);
    c.board->blur(0, 1, std::sqrt(left));
    copy(c, wide.texture.get(), tall);
    c.giveBack(std::move(image), 0);
    if (level) {
      image = c.borrow(0, light);
      c.board->use("amplia");
      copy(c, tall.texture.get(), image);
      c.giveBack(std::move(tall), level, light);
    } else
      image = std::move(tall);
    c.giveBack(std::move(wide), level, light);
    for (int n = 1; n <= level; ++n)
      c.giveBack(std::move(chain[size_t(n - 1)]), n, light);
    c.board->off();
    SDL_SetRenderTarget(c.r, before);
    return true;
  }
  // layer({blur, alpha, tint, blend, x, y, wave={size, length, time}, mirror}, função)
  static int layer(lua_State *l) {
    auto &c = self(l);
    luaL_checktype(l, 1, LUA_TTABLE);
    const float radius = std::clamp(field(l, 1, "blur", 0.f), 0.f, 200.f);
    const auto color = tint(l, 1, "tint", {1, 1, 1, std::clamp(field(l, 1, "alpha", 1.f), 0.f, 1.f)});
    const int mode = choice(field(l, 1, "blend", "normal"), {"normal", "add", "multiply"});
    const float dx = field(l, 1, "x", 0.f), dy = field(l, 1, "y", 0.f);
    float size = 0, length = 40, time = 0;
    if (lua_getfield(l, 1, "wave") != LUA_TNIL) {
      const int wave = lua_gettop(l);
      luaL_checktype(l, wave, LUA_TTABLE);
      size = field(l, wave, "size", 4.f);
      length = std::max(2.f, field(l, wave, "length", 40.f));
      time = field(l, wave, "time", 0.f);
    }
    lua_pop(l, 1);
    const bool mirrored = lua_getfield(l, 1, "mirror") != LUA_TNIL;
    const float mirror = mirrored ? c.pose.apply({0, num(l, -1)}).y : 0;
    lua_pop(l, 1);

    auto image = paint(l, 2, {0, 0, 0, 0}, Canvas::Blend::normal);
    const auto kind = blur(c, image, radius) ? Board::Kind::light : Board::Kind::thin;
    auto *t = image.texture.get();
    constexpr SDL_BlendMode modes[] = {SDL_BLENDMODE_BLEND_PREMULTIPLIED,
                                       SDL_BLENDMODE_ADD_PREMULTIPLIED, SDL_BLENDMODE_MUL};
    SDL_SetTextureBlendMode(t, modes[mode]);
    SDL_SetTextureScaleMode(t, c.screen.pixel ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    SDL_SetTextureColorModFloat(t, color.r * color.a, color.g * color.a, color.b * color.a);
    SDL_SetTextureAlphaModFloat(t, color.a);
    const float w = float(c.screen.w), h = float(c.screen.h);
    if (kind == Board::Kind::light)
      c.board->use("limita");
    if (size == 0 && !mirrored) {
      const SDL_FRect to{dx, dy, w, h};
      SDL_RenderTexture(c.r, t, nullptr, &to);
    } else {
      // Em faixas: cada uma desliza com a onda e, no reflexo, vem da altura espelhada.
      const float band = c.screen.pixel ? 1.f : 2.f;
      for (float y = mirrored ? std::max(0.f, std::floor(mirror)) : 0; y < h; y += band) {
        const float away = mirrored ? y - mirror : y;
        const float from = mirrored ? mirror - away - band : y;
        if (from <= -band || from >= h)
          continue;
        const float grow = mirrored ? std::min(1.f, away / 40) : 1; // calmo junto à margem
        float slide = size * grow * std::sin((away / length + time) * 2 * std::numbers::pi_v<float>);
        if (c.screen.pixel)
          slide = std::round(slide);
        const SDL_FRect source{0, from * c.scale, image.w, band * c.scale},
            to{dx + slide, dy + y, w, band};
        if (mirrored)
          SDL_RenderTextureRotated(c.r, t, &source, &to, 0, nullptr, SDL_FLIP_VERTICAL);
        else
          SDL_RenderTexture(c.r, t, &source, &to);
      }
    }
    c.board->off();
    c.giveBack(std::move(image), 0, kind);
    return 0;
  }
  // light(ambiente, função): escurece tudo o que já foi desenhado, menos onde a função põe luz
  static int light(lua_State *l) {
    auto &c = self(l);
    auto image = paint(l, 2, rgb(l, 1, 1), Canvas::Blend::add, Board::Kind::light);
    auto *t = image.texture.get();
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_MUL);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureColorModFloat(t, 1, 1, 1);
    SDL_SetTextureAlphaModFloat(t, 1);
    const SDL_FRect all{0, 0, float(c.screen.w), float(c.screen.h)};
    c.board->use("limita");
    SDL_RenderTexture(c.r, t, nullptr, &all);
    c.board->off();
    c.giveBack(std::move(image), 0, Board::Kind::light);
    return 0;
  }
  // glow(x,y,raio, cor [,alfa [,altura]]): disco macio, na mistura atual
  static int glow(lua_State *l) {
    auto &c = self(l);
    const float x = num(l, 1), y = num(l, 2), rx = num(l, 3), ry = num(l, 6, rx);
    const auto &img = c.soft(false);
    Canvas::Quad q;
    q.source = {0, 0, img.w, img.h};
    q.area = {x - rx, y - ry, 2 * rx, 2 * ry};
    q.color = rgb(l, 4, num(l, 5, 1));
    if (rx > 0 && ry > 0)
      c.quad(img, q);
    return 0;
  }
  // vignette([alfa [,cor]]): escurece os cantos da tela
  static int vignette(lua_State *l) {
    auto &c = self(l);
    const auto &img = c.soft(true);
    Canvas::Quad q;
    q.source = {0, 0, img.w, img.h};
    q.area = {0, 0, float(c.screen.w), float(c.screen.h)};
    q.color = lua_isnoneornil(l, 2) ? SDL_FColor{0, 0, 0, num(l, 1, .5f)} : rgb(l, 2, num(l, 1, .5f));
    const Restore<Canvas::Pose> pose(c.pose);
    const Restore<int> depth(c.depth);
    c.pose = {}, c.depth = 0;
    c.quad(img, q);
    return 0;
  }
  // mesh(nome, pontos, colunas [,{alpha, tint, src, filter}]): imagem presa a uma grade de
  // pontos {x1,y1, ...}, fileira por fileira. Capas, bandeiras, água, plantas ao vento.
  static int mesh(lua_State *l) {
    auto &c = self(l);
    const auto &img = c.image(str(l, 1, 200));
    const auto p = points(l, 2);
    const int cols = int(luaL_checkinteger(l, 3)), rows = cols > 1 ? int(p.size()) / cols : 0;
    check(cols > 1 && rows > 1 && int(p.size()) == cols * rows,
          "mesh: os pontos formam uma grade de pelo menos 2 × 2, com o número de colunas dado");
    SDL_FRect src{0, 0, img.w, img.h};
    if (lua_istable(l, 4) && lua_getfield(l, 4, "src") != LUA_TNIL) {
      const int at = lua_gettop(l);
      float *fields[] = {&src.x, &src.y, &src.w, &src.h};
      for (int k = 0; k < 4; ++k) {
        lua_rawgeti(l, at, k + 1);
        *fields[k] = num(l, -1);
        lua_pop(l, 1);
      }
    }
    auto color = tint(l, 4, "tint", {1, 1, 1, std::clamp(field(l, 4, "alpha", 1.f), 0.f, 1.f)});
    color = {color.r * color.a, color.g * color.a, color.b * color.a, color.a};
    std::vector<SDL_Vertex> v(p.size());
    for (int y = 0; y < rows; ++y)
      for (int x = 0; x < cols; ++x) {
        const auto n = size_t(y * cols + x);
        v[n].position = c.depth ? c.pose.apply(p[n]) : p[n];
        v[n].color = color;
        v[n].tex_coord = {(src.x + src.w * float(x) / float(cols - 1)) / img.w,
                          (src.y + src.h * float(y) / float(rows - 1)) / img.h};
      }
    std::vector<int> index;
    for (int y = 0; y + 1 < rows; ++y)
      for (int x = 0; x + 1 < cols; ++x) {
        const int a = y * cols + x, b = a + 1, d = a + cols, e = d + 1;
        index.insert(index.end(), {a, b, e, a, e, d});
      }
    auto *t = img.texture.get();
    constexpr SDL_BlendMode modes[] = {SDL_BLENDMODE_BLEND_PREMULTIPLIED,
                                       SDL_BLENDMODE_ADD_PREMULTIPLIED, SDL_BLENDMODE_MUL};
    const bool nearest = choice(field(l, 4, "filter", c.screen.pixel ? "nearest" : "linear"),
                                {"linear", "nearest"});
    SDL_SetTextureBlendMode(t, modes[int(c.mode)]);
    SDL_SetTextureScaleMode(t, nearest ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    SDL_SetTextureColorModFloat(t, 1, 1, 1);
    SDL_SetTextureAlphaModFloat(t, 1);
    check(SDL_RenderGeometry(c.r, t, v.data(), int(v.size()), index.data(), int(index.size())),
          SDL_GetError());
    return 0;
  }
};

void bindEffects(lua_State *l, Canvas &canvas) {
  constexpr luaL_Reg commands[] = {{"layer", guard<Effects::layer>},
                                   {"light", guard<Effects::light>},
                                   {"glow", guard<Effects::glow>},
                                   {"vignette", guard<Effects::vignette>},
                                   {"mesh", guard<Effects::mesh>},
                                   {nullptr, nullptr}};
  lua_pushglobaltable(l);
  lua_pushlightuserdata(l, &canvas);
  luaL_setfuncs(l, commands, 1);
  lua_pop(l, 1);
}
} // namespace adam
