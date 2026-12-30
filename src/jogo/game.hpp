#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/meter.hpp"
#include "estado/probe.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "fisica/physics.hpp"
#include "jogo/carvings.hpp"
#include "jogo/library.hpp"
#include "jogo/player.hpp"
#include "jogo/scenes.hpp"
#include "script/script.hpp"
#include "script/tables.hpp"

namespace adam {

// O texto dos arquivos de um jogo. Quem lê o disco é o app.
struct GameSource {
  std::string components;
  std::string rules;
  ReadAsset read;                            // os arquivos que as regras pedem com require
  std::optional<std::string> wave = {};      // wave.luau, se houver
  std::optional<std::string> controls = {};  // controls.luau, se houver
  std::shared_ptr<Library> library = {};     // a mesma da imagem; sem ela, a partida faz uma
};

// Uma partida: o mundo e as regras. Um passo é sempre 1/60 de segundo.
class Game {
 public:
  // Começa uma partida nova. A mesma semente dá os mesmos sorteios. O número de threads da física
  // não muda o resultado.
  // player é o que ficou guardado da última vez, se houver.
  static Result<Game> start(const GameSource& source, std::uint64_t seed, unsigned threads = 1,
                            const PlayerData* player = nullptr);
  // Continua do ponto em que a foto foi tirada.
  static Result<Game> open(const GameSource& source, std::span<const std::byte> photo, unsigned threads = 1);

  // Depois de um erro a partida não pode continuar: o passo ficou pela metade.
  Result<void> step(const Input& input);
  [[nodiscard]] const World& world() const { return *world_; }
  // Onde está cada corpo, para a imagem perguntar entre dois passos. Vazio antes do primeiro.
  [[nodiscard]] Probe* probe() const { return world_->frame() > 0 ? physics_.get() : nullptr; }
  // Quanto cada parte de um passo leva.
  [[nodiscard]] const Meter& meter() const { return meter_; }
  // Vazio se o jogo não tem onda.
  [[nodiscard]] const WaveShape* wave() const { return wave_.get(); }
  // De controls.luau. O app troca botões aqui; as regras só veem as ações.
  [[nodiscard]] Controls& controls() { return controls_; }
  // O que carregar adiantado: as cenas por perto, o que cada uma cita, e a forma física de um arquivo. As
  // duas últimas podem ser pedidas por qualquer thread.
  [[nodiscard]] std::vector<std::string> comingScenes() const { return scenes_->coming(); }
  [[nodiscard]] Result<SceneNeeds> needsOf(const std::string& scene) const { return scenes_->needsOf(scene); }
  void prepare(const SceneNeeds::Shaped& body) const { physics_->prepare(body.solid, body.hull); }
  // Um arquivo mudou no disco: os corpos e as cenas feitos dele mudam no próximo passo.
  Result<void> renew(const std::string& file);
  [[nodiscard]] std::vector<std::byte> photo() const { return world_->photo(physics_->memory()); }

 private:
  static Result<Game> create(const GameSource& source, World world, unsigned threads);

  Meter meter_;
  std::unique_ptr<World> world_;  // o script e a física guardam o endereço
  std::unique_ptr<const WaveShape> wave_;
  Controls controls_;
  std::shared_ptr<Library> library_;
  std::unique_ptr<Physics> physics_;  // guarda o endereço dela
  std::unique_ptr<Scenes> scenes_;
  std::unique_ptr<Carvings> carvings_;
  std::unique_ptr<Script> script_;  // guarda o endereço da física e das cenas
};

}  // namespace adam
