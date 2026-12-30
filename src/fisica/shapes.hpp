#pragma once
// Primeiro, como o Jolt pede.
#include <Jolt/Jolt.h>
//
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <string>
#include <string_view>
#include <utility>

#include "base/error.hpp"
#include "base/stock.hpp"
#include "estado/model.hpp"
#include "fisica/rows.hpp"

namespace adam {

// As formas dos corpos. As que vêm de arquivo são montadas uma vez e só mudam de tamanho.
class Shapes {
 public:
  explicit Shapes(FindSolid find) : find_(std::move(find)) {}

  // file é o arquivo de hull e mesh.
  Result<JPH::ShapeRefC> make(const BodyBuild& build, const std::string& file);
  // Adianta a forma de um arquivo. Qualquer thread pode chamar; se der errado, o erro sai em make.
  void prepare(BodyShape shape, const std::string& file);
  // O arquivo mudou no disco, e com ele as partes, que levam # depois do nome.
  void forget(const std::string& file);

 private:
  [[nodiscard]] Result<JPH::ShapeRefC> load(BodyShape shape, const std::string& file) const;

  FindSolid find_;
  std::uint64_t chunks_ = 0;  // quantos pedaços de mapa já pediram
  Stock<std::pair<std::string, BodyShape>, JPH::ShapeRefC> models_;
};

// solid é o arquivo ou uma parte dele, como em cave.map.luau#ledges.
[[nodiscard]] bool isFrom(std::string_view solid, std::string_view file);

// Quanto uma forma avança de at na direção dada, no mundo.
[[nodiscard]] float reachOf(const JPH::Shape& shape, JPH::QuatArg turn, JPH::Vec3Arg direction);

}  // namespace adam
