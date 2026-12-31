#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/stock.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "gpu/gpu.hpp"
#include "render/levels.hpp"
#include "render/shrink.hpp"

namespace adam {

// Acha um modelo de arquivo. Vazio se o nome não for de um arquivo de modelo.
using FindModel = std::function<Result<const ModelFile*>(const std::string& name)>;

// Uma imagem da pasta, ou de dentro de um modelo: o nome dele, # e o número dela.
using TextureKey = std::pair<std::string, Meaning>;
[[nodiscard]] std::string imageInside(const std::string& model, std::size_t image);

// Uma imagem à espera só da cópia para a placa. whole como em TextureId.
struct ReadyTexture {
  Staged data;
  bool whole = false;
};

// Um pedaço de modelo à espera só da cópia para a placa.
struct ReadyPart {
  Staged vertices, indices;
  std::optional<Staged> holds;
  std::vector<Level> levels;
  std::optional<std::size_t> image, relief, finish;  // das que vieram no arquivo
  Vec3 tint{1, 1, 1};
  float gloss = 0, metal = 0, soft = 0;
  bool repeats = false;
  Vec3 center;  // da esfera que o envolve, sem escala
  float radius = 0;
};
struct ReadyModel {
  std::vector<ReadyPart> parts;
  std::optional<Ground> ground;
  std::string imagesFrom;  // o modelo de que vêm as imagens
  std::size_t size = 0;    // em bytes
};

// A parte demorada de carregar: ler, abrir as imagens, reduzi-las e montar as malhas. Qualquer thread pode
// adiantá-la; quem pede algo que ninguém adiantou espera.
class Preparer {
 public:
  Preparer(const Gpu& gpu, ReadAsset read, FindModel find, Stash stash)
      : gpu_(gpu), read_(std::move(read)), find_(std::move(find)), stash_(std::move(stash)) {}

  void prepareTexture(const TextureKey& key);
  void prepareModel(const std::string& name);

  // Daqui para baixo, só a thread principal.
  Result<ReadyTexture> texture(const TextureKey& key);
  Result<ReadyModel> model(const std::string& name);
  [[nodiscard]] std::vector<TextureKey> readyTextures() const { return textures_.ready(); }
  [[nodiscard]] std::vector<std::string> readyModels() const { return models_.ready(); }
  // A placa soltou o que já tinha recebido: pode ser preciso preparar de novo.
  void again(const std::string& name);
  // O arquivo mudou no disco. As outras threads precisam estar paradas.
  void forget(const std::string& name);

 private:
  [[nodiscard]] Result<ReadyTexture> makeTexture(const TextureKey& key) const;
  Result<ReadyModel> makeModel(const std::string& name);
  [[nodiscard]] Result<ReadyPart> makePart(const ModelPart& part) const;

  const Gpu& gpu_;
  ReadAsset read_;
  FindModel find_;
  Stash stash_;  // as imagens comprimidas
  Stock<TextureKey, ReadyTexture> textures_;
  Stock<std::string, ReadyModel> models_;
};

}  // namespace adam
