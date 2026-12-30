#pragma once
#include <optional>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "estado/scene_file.hpp"
#include "estado/schema.hpp"

struct lua_State;

namespace adam {

// O valor que está neste lugar da pilha, se for de um tipo que um campo aceita.
[[nodiscard]] std::optional<Value> readValue(lua_State* state, int index);

// Lê um arquivo de cena, que devolve o que há nela:
//   return { state = { haze = 200 }, objects = {
//     { "look", "body", called = "crate", at = vector.create(0, 1, 0), model = "box" },
//     { "scene", sceneFile = "tree.scene.luau", at = vector.create(4, 0, 0) } } }
Result<SceneFile> readSceneFile(const std::string& file, std::string_view source);

}  // namespace adam
