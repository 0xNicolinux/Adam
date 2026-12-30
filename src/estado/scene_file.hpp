#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

using FieldValues = std::vector<std::pair<std::string, Value>>;

// Um objeto escrito em um arquivo de cena.
struct SceneObject {
  std::vector<std::string> components;
  std::string called;  // para as regras e para os outros objetos do arquivo
  FieldValues fields;
  // Se ele for uma cena: campos que mudam nas peças dela, pelo nome de cada uma.
  std::map<std::string, FieldValues> changes;
};

// Um arquivo .scene.luau. Os nomes ainda não foram conferidos contra os componentes do jogo.
struct SceneFile {
  FieldValues state;  // campos do objeto state, como o céu e a câmera
  std::vector<SceneObject> objects;
};

}  // namespace adam
