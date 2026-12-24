#pragma once
#include "media/assets.hpp"
#include <array>
#include <functional>
#include <future>
#include <map>
#include <string>
#include <vector>

// Palco: cena de 2D com profundidade, iluminada na placa. O jogo continua em 2D: figuras viradas
// para a câmera, cada uma com mapas de normal, rugosidade e profundidade, sobre um chão em grade.
// O resultado é uma textura que o Canvas desenha como qualquer outra.
namespace adam {
struct Vec3 {
  float x = 0, y = 0, z = 0;
};
struct Vec4 {
  float x = 0, y = 0, z = 0, w = 0;
};
using Mat4 = std::array<float, 16>; // por colunas

class Stage {
public:
  // O que a cena pede ao abrir: câmera, sol, céu, névoa, água, nuvens e acabamento.
  struct Setup {
    Vec3 eye, speed;
    float yaw = 0, pitch = 0, roll = 0, focal = 540; // focal em unidades lógicas da tela
    float time = 0, dt = 1.f / 60;
    Vec3 sun{0.4f, 0.6f, 0.5f}, sunColor{3, 3, 3};
    float sunSize = .0047f, sunDisc = 1, cloudShade = 0;
    std::string skyA, skyB;
    float skyMix = 0, skyPower = 1, yawA = 0, yawB = 0;
    float fog = 0, fogDrop = .01f, fogStart = 0, fogMax = 1, halo = 1;
    Vec3 fogTint{1, 1, 1};
    Vec3 wind{1, 0, 0}; // x, z, força
    // Além da cena: chão até o horizonte e serras. farAt é a distância da primeira (0 = nada).
    float farAt = 0, farPatch = 1500, farHeight = 600, farSnow = 0, farWater = 0;
    bool farRidges = true;
    Vec3 farA, farB, farRidge;
    bool water = false;
    float level = 0, waves = .3f, foam = 1, ripple = .06f;
    Vec3 deep{.02f, .08f, .1f}, clear{.35f, .12f, .09f};
    float cloudBase = 0, cloudTop = 0, cover = 0, dense = 0, cloudSize = 1;
    Vec3 cloudTint{1, 1, 1}, bounce{};
    float wet = 0;
    float exposure = 1, bloom = .06f, rays = 0, grain = .015f, vignette = .25f;
    float saturation = 1, contrast = 1, sharpen = .5f, shutter = .5f;
    Vec3 shadowTint{1, 1, 1}, lightTint{1, 1, 1};
    float focusNear = 0, blur = 0;
    Vec3 sight; // quem a câmera segue; as malhas na frente se abrem num raio sightWide
    float sightWide = 0;
    float shadowNear = 60, shadowFar = 340, shadowAt = 40;
    float quality = 1; // fração da resolução em que a cena é calculada
  };
  // Quanto a placa trabalha, sem mudar a cena. O jogador escolhe em s.persist.settings.video; os níveis
  // prontos estão em src/api/opcoes.lua. Os valores daqui são os da predefinição Alta.
  struct Detail {
    float scale = 1; // resolução interna: fração da tela, até 2
    int shadows = 2, clouds = 3, water = 2, foliage = 2, textures = 2;
    int aa = 3;    // 0 nada, 1 rápida, 2 SMAA, 3 temporal, 4 temporal com SMAA
    int sharp = 1; // 0 sem nitidez, 1 a que o jogo pede, 2 mais
    bool ao = true, blur = true, bloom = true, rays = true, grain = true;
  };
  struct Card { // igual ao de cartao.vert
    Vec4 at, rect, uv, tint, vel, kind, base, stripe;
  };
  struct Figure { // uma entrada de NOME_mapa.json
    int sheet = -1;
    float x = 0, y = 0, w = 0, h = 0, ax = 0, ay = 0, k = 1, deep = 0;
  };
  struct Ground { // grade com uma fileira extra de cada lado, usada só para as normais
    std::vector<float> x, z, h;
    std::vector<std::vector<float>> weight; // um por camada
    std::vector<std::string> layers;
    std::vector<float> size;
  };

  Stage(SDL_Renderer *r, fs::path folder);
  ~Stage();
  Stage(const Stage &) = delete;
  Stage &operator=(const Stage &) = delete;

  // live: janela, com história entre quadros. Senão, cada captura soma várias amostras do mesmo
  // instante, e o mesmo estado dá sempre a mesma imagem.
  void begin(const Setup &setup, bool live);
  void detail(const Detail &d);
  // Monta todos os pipelines de uma vez, em paralelo. progress recebe de 0 a 1 enquanto isso.
  void warm(const std::function<void(float)> &progress);
  const Figure &figure(const std::string &map, const std::string &id);
  void card(const Figure &f, Card c);  // completa rect e uv a partir da figura
  void plain(const Card &c);           // fumaça, brilho, risco
  bool hasBatch(const std::string &key);
  void openBatch(const std::string &key);
  void closeBatch();
  void ground(const std::string &key, const std::function<Ground()> &make);
  // Bloco pronto, NOME.bloco: um pedaço de chão e as figuras que ficam sobre ele.
  void chunk(const std::string &name);
  // Malha livre com a matéria do chão, de NOME.malha: arcos, cavernas e tudo o que uma grade de alturas não faz.
  void solid(const std::string &name);
  void preload(const std::string &name, bool ground = false);
  // Desenha tudo e devolve a textura, do tamanho pedido em pixels.
  SDL_Texture *finish(int w, int h);
  int drawn = 0;

private:
  struct Impl;
  std::unique_ptr<Impl> my;
};
} // namespace adam
