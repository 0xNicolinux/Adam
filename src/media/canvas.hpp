#pragma once
#include "assets.hpp"
#include "core/script.hpp"
#include "palco/palco.hpp"
#include "placa.hpp"
#include "shapes.hpp"
#include <chrono>
#include <future>
#include <functional>
#include <optional>

namespace adam {
// Tela lógica do jogo, lida de scene.json: "screen": {"w":320,"h":180,"pixel":true}.
struct Screen {
  int w = 960, h = 540;
  bool stage = false; // cena iluminada na placa (palco): precisa de Vulkan
  bool pixel = false; // pixel art: sem borda suavizada nem filtro nas imagens
  // Campos que a janela interpola em telas acima de 60 Hz ("smooth").
  std::vector<std::string> smooth{"entities.*.x", "entities.*.y", "cam.x", "cam.y"};
  static Screen of(const J &scene);
};

// Executa draw.lua numa VM separada e desenha com o SDL_Renderer. Cada quadro nasce só do
// estado: redesenhar um quadro parado dá a mesma imagem.
class Canvas {
public:
  Canvas(SDL_Renderer *renderer, fs::path folder, Screen screen);
  Canvas(const Canvas &) = delete;
  Canvas &operator=(const Canvas &) = delete;
  void draw(const J &state);
  // Relê draw.lua e assets/. Se falhar, o que estava carregado continua valendo.
  void reload(const J &state);
  // Texto da própria engine (erros), sem passar pelo Lua.
  // A placa perdeu o conteúdo dos alvos (troca de tela cheia no Windows).
  void forget();
  // Monta o que a placa precisa antes do primeiro quadro. progress vai de 0 a 1.
  void prepare(const std::function<void(float)> &progress);
  // Tela de espera da própria engine.
  void waiting(const std::string &title, float done);
  // Predefinição que vale quando o jogador deixa no automático: 1 (mínima) a 5 (ultra).
  int level = 4;
  // Na janela os quadros têm história; numa captura, não.
  bool live = false;
  // Tempo de jogo, em segundos, desde o quadro anterior: numa tela de 180 Hz, um terço de um passo.
  float elapsed = 1.f / 60;
  void message(const std::string &title, const std::string &body);

private:
  friend struct Commands;
  friend struct Effects;
  friend struct StageCommands;
  enum class Blend { normal, add, multiply };
  struct Image {
    Board::Texture texture;
    float w = 0, h = 0;
    float fullW = 0, fullH = 0; // a textura, quando maior que a imagem (textos)
    unsigned long used = 0;
  };
  // Posição, giro (graus) e escala acumulados por transform e camera.
  struct Pose {
    float x = 0, y = 0, zoom = 1, angle = 0, c = 1, s = 0;
    SDL_FPoint apply(SDL_FPoint p) const {
      return {x + p.x * c - p.y * s, y + p.x * s + p.y * c};
    }
    Pose then(float dx, float dy, float degrees, float scale) const;
  };
  // Tudo o que uma recarga substitui.
  struct Loaded {
    Script lua;
    Fonts fonts;
    std::map<std::string, Image> images, texts, backdrops;
    Loaded(const fs::path &folder);
  };
  struct Quad {
    SDL_FRect area{}, source{};
    SDL_FColor color{1, 1, 1, 1};
    float angle = 0;
    bool flip = false, nearest = false;
  };

  SDL_Renderer *r;
  fs::path folder;
  Screen screen;
  std::unique_ptr<Board> board;
  Image sheet; // onde o 2D é desenhado, com mais bits que a tela; pixel art e palco vão direto
  std::unique_ptr<Loaded> now;
  std::unique_ptr<Stage> stage;
  J video;          // s.persist.settings.video do quadro
  J applied = false; // o que o palco já recebeu: [video, level]
  Stage &theStage();
  bool staging = false; // dentro de stage(...)
  float scale = 1; // pixels da tela por unidade lógica
  float reading = 1; // tamanho do texto escolhido pelo jogador
  unsigned long count = 0;
  Pose pose;
  int depth = 0;
  size_t loaded = 0; // bytes de imagens
  std::map<std::string, std::future<SurfacePtr>> coming; // imagens lidas antes da hora
  bool sent = false; // já subiu uma delas neste quadro
  bool caching = false;
  int layers = 0; // dentro de quantos layer/light
  std::map<std::pair<int, Board::Kind>, std::vector<Image>> spare;
  std::map<std::pair<int, int>, std::vector<Image>> oldTexts; // texturas de textos que saíram, por tamanho
  Image write(SDL_Surface *surface); // como upload, numa textura reaproveitada
  void dropTexts(bool all);
  std::optional<SDL_Rect> clip;
  Blend mode = Blend::normal;

  std::unique_ptr<Loaded> open();
  void begin();
  void unloadIdle();
  float detail() const { return scale * pose.zoom; }
  float fringe() const { return screen.pixel ? 0 : 1 / detail(); }
  Image upload(SDL_Surface *surface) const;
  void deliver(SDL_Texture *before); // da folha para a tela
  // shape devolve só a silhueta, em branco; swaps troca cores exatas (0xRRGGBB).
  const Image &image(const std::string &name, bool shape = false,
                     const std::vector<std::pair<Uint32, Uint32>> &swaps = {});
  // Lê sem travar o quadro e sobe para a placa uma por quadro.
  void prefetch(const std::string &name);
  // Alvos de desenho do tamanho da tela divididos por 2^level, reaproveitados entre quadros.
  Image borrow(int level, Board::Kind kind = Board::Kind::thin);
  void giveBack(Image &&image, int level, Board::Kind kind = Board::Kind::thin);
  const Image &soft(bool edge); // disco macio (luz) ou borda macia (vinheta)
  void mesh(const Mesh &mesh);
  void quad(const Image &image, Quad quad);
  void tilted(const Image &image, const Quad &quad);
  // Escala em que o texto é rasterizado, para não borrar dentro de transform.
  float textScale() const;
  void text(float x, float y, const std::string &str, SDL_FColor color, TextStyle style,
            int valign);
};
} // namespace adam
