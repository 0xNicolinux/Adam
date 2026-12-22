#pragma once
#include "assets/model.hpp"
#include "core/json.hpp"
#include <filesystem>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

// Cena 3D de modelos GLB em hierarquia, com edição e desfazer. Sem OpenGL.
namespace adam::editor {
struct SceneDocument {
  J scene;
  std::filesystem::path root;
  std::map<std::string, models::Model> cache;
  std::vector<J> past, future;
  unsigned selected = 0;

  // path aponta para o scene.json. Os modelos ficam em assets ao lado.
  explicit SceneDocument(const std::filesystem::path &path);
  J &nodes() { return scene["entities"]; }
  unsigned index(const std::string &id);
  glm::mat4 matrix(unsigned n, unsigned depth = 0);
  const models::Model &model(unsigned n);
  // Valida a cena e devolve transformações, limites e triângulos.
  J inspect();
  // Aplica select, move, rotate, scale, add, delete, undo ou redo.
  void edit(const J &cmd);
  void save(const std::string &path);
};
} // namespace adam::editor
