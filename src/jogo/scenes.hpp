#pragma once
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/stock.hpp"
#include "estado/family.hpp"
#include "estado/scene_file.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// O que uma cena vai pedir ao disco.
struct SceneNeeds {
  struct Shaped {
    std::string solid;
    bool hull = false;
  };
  std::vector<std::string> scenes;  // as que abrem junto com ela
  std::vector<std::string> models, images, reliefs, finishes;
  std::vector<std::string> arounds;  // a luz do céu, em .hdr
  std::vector<std::string> shaders;  // os do jogo, em .slang
  std::vector<Shaped> solids;
};

// Cria e tira do mundo o que está nos arquivos de cena. Tudo o que ele decide sai do estado da partida: o
// tempo que o disco leva não muda nada.
class Scenes final : public Stage {
 public:
  Scenes(World& world, ReadAsset read) : world_(world), read_(std::move(read)) {}

  Result<EntityId> open(const std::string& file, Vec3 at, Vec3 turn) override;
  // Abre o que chegou perto, fecha o que ficou longe e põe cada filho no lugar.
  Result<void> step();
  // O arquivo mudou no disco: as cenas abertas dele recomeçam no próximo passo.
  Result<void> renew(const std::string& file);

  // As cenas abertas e as que a câmera está perto de abrir.
  [[nodiscard]] std::vector<std::string> coming() const;
  // Os arquivos que uma cena cita. Lê o dela, se for preciso. Qualquer thread pode chamar.
  [[nodiscard]] Result<SceneNeeds> needsOf(const std::string& name);

  [[nodiscard]] static bool isFile(const std::string& name) { return name.ends_with(".scene.luau"); }

 private:
  using Known = std::shared_ptr<const SceneFile>;

  Result<Known> file(const std::string& name);
  [[nodiscard]] Result<Known> load(const std::string& name) const;
  [[nodiscard]] double distanceTo(EntityId scene) const;
  Result<void> fill(EntityId scene);
  Result<void> refuseLoop(EntityId scene, const std::string& name) const;
  // O que a linha do arquivo de fora, que criou esta cena, muda nas peças dela.
  Result<const SceneObject*> lineOf(EntityId scene, Known& keep);
  [[nodiscard]] bool isNear(EntityId scene) const;

  World& world_;
  ReadAsset read_;
  Stock<std::string, Known> files_;
  std::set<std::string> stale_;  // mudaram no disco desde o último passo
};

}  // namespace adam
