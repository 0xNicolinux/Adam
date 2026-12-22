#include "document.hpp"
#include "assets/names.hpp"
#include "json_vec.hpp"
#include <stdexcept>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>

namespace adam::editor {
namespace fs = std::filesystem;
using three::V;

SceneDocument::SceneDocument(const fs::path &path)
    : root(path.parent_path() / "assets") {
  std::ifstream f(path);
  scene = parse(f);
  inspect();
}
unsigned SceneDocument::index(const std::string &id) {
  for (unsigned n = 0; n < nodes().size(); n++)
    if (nodes()[n]["id"].asString() == id)
      return n;
  throw std::runtime_error("missing node " + id);
}
glm::mat4 SceneDocument::matrix(unsigned n, unsigned depth) {
  check(depth < 48, "scene cycle or hierarchy too deep");
  const auto &e = nodes()[n];
  auto m = glm::mat4(1);
  if (e.isMember("parent"))
    m = matrix(index(e["parent"].asString()), depth + 1);
  auto scale = e.get("scale", 1).asFloat();
  check(scale > 0, "invalid scale");
  return glm::scale(glm::rotate(glm::translate(m, vector3(e["position"])),
                                glm::radians(e.get("yaw", 0).asFloat()),
                                V(0, 1, 0)),
                    V(scale));
}
const models::Model &SceneDocument::model(unsigned n) {
  auto file = nodes()[n]["model"].asString();
  check(plainName(file), "invalid model path");
  return cache.try_emplace(file, root / file).first->second;
}
J SceneDocument::inspect() {
  check(nodes().isArray() && nodes().size() > 0, "empty scene");
  J r;
  int triangles = 0;
  for (unsigned i = 0; i < nodes().size(); i++) {
    auto name = nodes()[i]["id"].asString();
    check(!name.empty() && index(name) == i, "duplicate or missing id");
    auto &m = model(i);
    triangles += m.triangles;
    auto t = matrix(i);
    J info;
    info["world"] = array3(V(t[3]));
    info["triangles"] = int(m.triangles);
    info["min"] = array3(m.low);
    info["max"] = array3(m.high);
    r["nodes"][name] = info;
  }
  r["triangles"] = triangles;
  r["models"] = int(cache.size());
  r["scene"] = scene;
  return r;
}
void SceneDocument::edit(const J &cmd) {
  if (cmd.isMember("select"))
    selected = index(cmd["select"].asString());
  if (cmd.isMember("undo") || cmd.isMember("redo")) {
    auto &src = cmd.isMember("undo") ? past : future;
    auto &dst = cmd.isMember("undo") ? future : past;
    if (!src.empty()) {
      dst.push_back(scene);
      scene = src.back();
      src.pop_back();
      selected %= nodes().size();
    }
    return;
  }
  if (!cmd.isMember("move") && !cmd.isMember("rotate") &&
      !cmd.isMember("scale") && !cmd.isMember("add") &&
      !cmd.isMember("delete"))
    return;
  auto old = scene;
  unsigned previous = selected;
  try {
    if (cmd.isMember("add")) {
      nodes().append(cmd["add"]);
      selected = nodes().size() - 1;
    }
    auto &e = nodes()[selected];
    if (cmd.isMember("move"))
      e["position"] = array3(vector3(e["position"]) + vector3(cmd["move"]));
    if (cmd.isMember("rotate"))
      e["yaw"] = e.get("yaw", 0).asFloat() + cmd["rotate"].asFloat();
    if (cmd.isMember("scale"))
      e["scale"] = cmd["scale"];
    if (cmd.isMember("delete")) {
      J gone;
      nodes().removeIndex(selected, &gone);
      selected = 0;
    }
    inspect();
  } catch (...) {
    scene = old;
    selected = previous;
    throw;
  }
  past.push_back(old);
  if (past.size() > 64)
    past.erase(past.begin());
  future.clear();
}
void SceneDocument::save(const std::string &path) {
  std::ofstream out(path + ".tmp");
  out << scene << '\n';
  out.close();
  check(out.good(), "scene save failed");
  fs::rename(path + ".tmp", path);
}
} // namespace adam::editor
