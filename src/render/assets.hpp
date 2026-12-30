#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/meter.hpp"
#include "estado/model.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/levels.hpp"
#include "render/preparer.hpp"
#include "render/shrink.hpp"

namespace adam {

// Um pedaço de modelo já na placa, com o material dele.
struct LoadedPart {
  BufferId vertices, indices;
  std::optional<BufferId> holds;  // só se segue ossos
  std::uint32_t corners = 0;      // quantos vértices
  std::vector<Level> levels;
  std::optional<SolidId> solid;  // a forma para os raios, se algo já a pediu
  TextureId image, relief, finish;
  Vec3 tint{1, 1, 1};
  float gloss = 0, metal = 0, soft = 0;
  bool repeats = false;
  Vec3 center;  // da esfera que o envolve, sem escala
  float radius = 0;
};

struct LoadedModel {
  std::vector<LoadedPart> parts;
  std::optional<Ground> ground;
};

// Os modelos e as imagens do jogo na placa. Cada um vai para lá na primeira vez em que aparece.
class Assets {
 public:
  Assets(Gpu& gpu, ReadAsset read, FindModel find, Stash stash)
      : gpu_(&gpu),
        preparer_(std::make_unique<Preparer>(gpu, std::move(read), std::move(find), std::move(stash))),
        limit_(gpu.memory() / 10 * 6) {}

  // Para as threads que adiantam o carregamento.
  [[nodiscard]] Preparer& preparer() { return *preparer_; }
  // Manda à placa o que já está pronto, um pouco por quadro. O que o quadro precisar vai de qualquer jeito.
  Result<void> settle();

  // Quantos bytes os modelos e as imagens podem ocupar na placa antes de soltar os que ninguém usa há mais
  // tempo. Sem isso, seis décimos da memória dela.
  void limit(std::size_t bytes) { limit_ = bytes; }
  [[nodiscard]] std::size_t held() const { return held_; }
  // O que o quadro teve de esperar porque ninguém adiantou, pelo nome.
  [[nodiscard]] const Meter& late() const { return late_; }

  Result<const LoadedModel*> model(const std::string& name);
  // A forma de um pedaço de modelo para os raios, e que versão dele ela segue. Só para o que não segue ossos.
  struct Raised {
    SolidId solid;
    Level level;
  };
  Result<Raised> raised(const std::string& model, std::size_t part);
  // Um PNG da pasta do jogo. O nome vazio é a imagem branca.
  Result<TextureId> texture(const std::string& name, Meaning meaning);
  // Troca o que veio deste arquivo pela versão nova dele. Se ela não servir, a antiga continua.
  Result<void> renew(const std::string& name);

 private:
  // size em bytes; used é o quadro em que apareceu pela última vez.
  struct Texture {
    TextureId id;
    std::size_t size = 0;
    std::uint64_t used = 0;
  };
  struct Model {
    LoadedModel loaded;
    std::size_t size = 0;
    std::uint64_t used = 0;
  };
  using Textures = std::map<TextureKey, Texture>;

  Result<void> makeRoom();
  Result<void> drop(const Texture& texture);
  Result<void> drop(const Model& model);
  Result<void> renewModel(const std::string& name);
  Textures takeFrom(const std::string& name);
  Result<LoadedPart> upload(const ReadyPart& part);
  Result<LoadedModel> uploadAll(const ReadyModel& ready);
  Result<void> dropChunks();

  static constexpr double noticed = 1;  // em milissegundos
  Gpu* gpu_;
  Meter late_;
  std::unique_ptr<Preparer> preparer_;
  bool raising_ = false;   // o jogo usa raios: a forma de cada modelo vai com ele
  std::size_t moved_ = 0;  // bytes mandados desde que settle começou
  std::size_t held_ = 0, limit_ = 0;
  std::uint64_t frame_ = 0;
  std::map<std::string, Model> models_;
  Textures textures_;
};

}  // namespace adam
