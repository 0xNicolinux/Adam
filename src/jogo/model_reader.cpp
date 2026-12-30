#include "jogo/model_reader.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "jogo/glb.hpp"

namespace adam {
namespace {

using Json = nlohmann::json;
constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
constexpr std::size_t maxJoints = 1024;
constexpr float maxSeconds = 120;

template <std::size_t N>
std::array<float, N> list(const Json& json, const char* name, std::array<float, N> otherwise) {
  const auto found = json.find(name);
  if (found == json.end()) return otherwise;
  if (!found->is_array() || found->size() != N)
    throw BadModel(std::format("{} precisa de {} números", name, N));
  for (std::size_t i = 0; i < N; ++i) otherwise.at(i) = found->at(i).get<float>();
  return otherwise;
}

Vec3 vecOf(const float* v) { return {v[0], v[1], v[2]}; }

// Quantos itens tem uma lista do arquivo, que pode faltar.
std::size_t countOf(const Glb& glb, const char* name) {
  const auto found = glb.json().find(name);
  return found == glb.json().end() ? 0 : found->size();
}

class Reader {
 public:
  explicit Reader(std::string_view file) : glb_(file) {}

  ModelFile read() {
    readNodes();
    if (countOf(glb_, "skins") > 1) throw BadModel("só cabe um esqueleto por arquivo");
    if (countOf(glb_, "skins") == 1) readJoints();
    for (std::size_t i = 0; i < nodes_.size(); ++i) {
      if (glb_.item("nodes", i).contains("mesh")) readMesh(i);
    }
    if (out_.parts.empty()) throw BadModel("o arquivo não tem malha");
    for (std::size_t i = 0; i < countOf(glb_, "images"); ++i) {
      out_.images.emplace_back(glb_.view(glb_.item("images", i).at("bufferView").get<std::size_t>()));
    }
    for (std::size_t i = 0; i < countOf(glb_, "animations"); ++i) readClip(glb_.item("animations", i));
    return std::move(out_);
  }

 private:
  struct Node {
    std::size_t parent = none;
    Vec3 at, scale{1, 1, 1};
    Quat turn;
  };

  void readNodes() {
    nodes_.resize(countOf(glb_, "nodes"));
    for (std::size_t i = 0; i < nodes_.size(); ++i) {
      const Json& json = glb_.item("nodes", i);
      if (json.contains("matrix")) throw BadModel("um objeto usa matrix; exporte posição, giro e escala");
      Node& node = nodes_[i];
      node.at = vecOf(list<3>(json, "translation", {0, 0, 0}).data());
      node.scale = vecOf(list<3>(json, "scale", {1, 1, 1}).data());
      const auto q = list<4>(json, "rotation", {0, 0, 0, 1});
      node.turn = normalized(Quat{q[0], q[1], q[2], q[3]});
      const auto children = json.find("children");
      if (children == json.end()) continue;
      for (const Json& child : *children) {
        const auto at = child.get<std::size_t>();
        if (at >= nodes_.size() || nodes_[at].parent != none) throw BadModel("a árvore de objetos não fecha");
        nodes_[at].parent = i;
      }
    }
  }

  // Do objeto para o modelo.
  [[nodiscard]] Rows place(std::size_t index) const {
    Rows out = rowsOf({});
    std::size_t left = nodes_.size();
    for (std::size_t i = index; i != none; i = nodes_[i].parent) {
      if (left-- == 0) throw BadModel("a árvore de objetos dá voltas");
      const Node& node = nodes_[i];
      Rows own = rowsOf({.turn = node.turn, .at = node.at});
      for (Row& row : own) {
        row[0] *= node.scale.x;
        row[1] *= node.scale.y;
        row[2] *= node.scale.z;
      }
      out = after(own, out);
    }
    return out;
  }

  void readJoints() {
    const Json& skin = glb_.item("skins", 0);
    const auto listed = skin.at("joints").get<std::vector<std::size_t>>();
    if (listed.empty() || listed.size() > maxJoints) throw BadModel("ossos demais, ou nenhum");
    std::vector<std::size_t> placeOf(nodes_.size(), none);  // de nodes para a lista do arquivo
    for (std::size_t i = 0; i < listed.size(); ++i) {
      if (listed[i] >= nodes_.size() || placeOf[listed[i]] != none) throw BadModel("há um osso repetido");
      placeOf[listed[i]] = i;
    }
    jointOfNode_.assign(nodes_.size(), none);
    order_.assign(listed.size(), none);
    // Os pais primeiro. Cada volta acha ao menos um osso, ou a árvore dá voltas.
    while (out_.joints.size() < listed.size()) {
      const std::size_t before = out_.joints.size();
      for (std::size_t i = 0; i < listed.size(); ++i) {
        const std::size_t parent = nodes_[listed[i]].parent;
        const bool root = parent == none || placeOf[parent] == none;
        if (order_[i] != none || (!root && jointOfNode_[parent] == none)) continue;
        order_[i] = jointOfNode_[listed[i]] = out_.joints.size();
        addJoint(listed[i], root ? none : jointOfNode_[parent]);
      }
      if (out_.joints.size() == before) throw BadModel("a árvore de ossos dá voltas");
    }
    readHelpers(listed);
    readStrands();
    const auto binds = glb_.numbers(skin.at("inverseBindMatrices").get<std::size_t>(), "MAT4");
    if (binds.size() != listed.size() * 16) throw BadModel("faltam posições de repouso dos ossos");
    out_.toJoint.resize(listed.size());
    for (std::size_t i = 0; i < listed.size(); ++i) {
      for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t c = 0; c < 4; ++c)
          out_.toJoint[order_[i]].at(row).at(c) = binds[(i * 16) + (c * 4) + row];
      }
    }
  }

  void addJoint(std::size_t node, std::size_t parent) {
    const Json& json = glb_.item("nodes", node);
    Joint joint{.name = json.value("name", std::string()),
                .rest = {.turn = nodes_[node].turn, .at = nodes_[node].at}};
    if (length(nodes_[node].scale - Vec3{1, 1, 1}) > 0.01F) {
      throw BadModel(std::format("o osso {} tem escala; aplique-a antes de exportar", joint.name));
    }
    if (parent != none) joint.parent = parent;
    if (const auto extras = json.find("extras"); extras != json.end()) {
      joint.planted = extras->value("planted", false);
      joint.gaze = extras->value("gaze", 0.0F);
    }
    out_.joints.push_back(std::move(joint));
  }

  [[nodiscard]] std::size_t jointNamed(const std::string& name) const {
    const auto found = std::ranges::find(out_.joints, name, &Joint::name);
    if (found == out_.joints.end()) throw BadModel(std::format("não há um osso chamado {}", name));
    return static_cast<std::size_t>(found - out_.joints.begin());
  }

  void readHelpers(const std::vector<std::size_t>& listed) {
    for (std::size_t i = 0; i < listed.size(); ++i) {
      const Json& json = glb_.item("nodes", listed[i]);
      const auto extras = json.find("extras");
      if (extras == json.end() || !extras->contains("helper")) continue;
      const Json& helper = extras->at("helper");
      out_.joints[order_[i]].helper = {.from = jointNamed(helper.at("from").get<std::string>()),
                                       .to = jointNamed(helper.at("to").get<std::string>()),
                                       .swing = helper.at("swing").get<float>(),
                                       .twist = helper.at("twist").get<float>()};
    }
  }

  void readStrands() {
    const auto extras = glb_.json().find("extras");
    if (extras == glb_.json().end()) return;
    const auto each = [&](const char* name, auto take) {
      const auto found = extras->find(name);
      if (found != extras->end()) std::ranges::for_each(*found, take);
    };
    each("capsules", [this](const Json& json) {
      out_.capsules.push_back({.joint = jointNamed(json.at("joint").get<std::string>()),
                               .a = vecOf(list<3>(json, "a", {0, 0, 0}).data()),
                               .b = vecOf(list<3>(json, "b", {0, 0, 0}).data()),
                               .radius = positive(json.at("radius").get<float>())});
    });
    each("strands", [this](const Json& json) { out_.strands.push_back(readStrand(json)); });
    each("ties", [this](const Json& json) {
      const Tie tie{.a = jointNamed(json.at(0).get<std::string>()),
                    .b = jointNamed(json.at(1).get<std::string>())};
      const auto loose = [this](std::size_t joint) {
        return std::ranges::none_of(out_.strands, [joint](const Strand& strand) {
          return std::ranges::contains(strand.beads, joint, &Bead::joint);
        });
      };
      if (loose(tie.a) || loose(tie.b)) throw BadModel("ties só liga ossos que estão em strands");
      out_.ties.push_back(tie);
    });
  }

  static float positive(float value) {
    if (!(value >= 0 && value < 1000)) throw BadModel("um número da física dos fios está fora do razoável");
    return value;
  }

  [[nodiscard]] Strand readStrand(const Json& json) const {
    Strand strand{.beads = {},
                  .closed = json.value("closed", false),
                  .calm = positive(json.value("calm", 0.0F)),
                  .air = positive(json.value("air", 0.0F)),
                  .fall = positive(json.value("fall", 1.0F)),
                  .radius = positive(json.value("radius", 0.0F)),
                  .hits = json.value("hits", std::vector<std::size_t>())};
    for (const Json& json_bead : json.at("beads")) {
      Bead bead{.joint = jointNamed(json_bead.at(0).get<std::string>()),
                .pull = json_bead.at(1).get<float>(),
                .mass = json_bead.size() > 2 ? json_bead.at(2).get<float>() : 1.0F,
                .stray = json_bead.size() > 3 ? positive(json_bead.at(3).get<float>()) : 1000};
      if (!(bead.pull < 1000 && bead.mass > 0 && bead.mass < 1000))
        throw BadModel("um ponto de fio está sem peso ou rígido demais");
      if (std::ranges::contains(strand.beads, bead.joint, &Bead::joint))
        throw BadModel("um fio passa duas vezes pelo mesmo osso");
      strand.beads.push_back(bead);
    }
    if (strand.beads.empty()) throw BadModel("há um fio sem pontos");
    if (std::ranges::any_of(strand.hits, [this](std::size_t i) { return i >= out_.capsules.size(); })) {
      throw BadModel("um fio esbarra em uma cápsula que não existe");
    }
    return strand;
  }

  void readMesh(std::size_t node) {
    const Json& json = glb_.item("nodes", node);
    const bool skinned = json.contains("skin");
    // Quem segue ossos já está no lugar do modelo; o resto leva o lugar do objeto.
    const Rows place = skinned ? rowsOf({}) : this->place(node);
    for (const Json& piece : glb_.item("meshes", json.at("mesh").get<std::size_t>()).at("primitives")) {
      if (piece.value("mode", 4) != 4) throw BadModel("a malha precisa ser de triângulos");
      ModelPart part = readShape(piece, place);
      if (skinned) part.holds = readHolds(piece.at("attributes"), part.vertices.size());
      readMaterial(piece, part);
      out_.parts.push_back(std::move(part));
    }
  }

  [[nodiscard]] ModelPart readShape(const Json& piece, const Rows& place) const {
    const Json& from = piece.at("attributes");
    const auto at = glb_.numbers(from.at("POSITION").get<std::size_t>(), "VEC3");
    const auto normal = glb_.numbers(from.at("NORMAL").get<std::size_t>(), "VEC3");
    std::vector<float> uv;
    if (from.contains("TEXCOORD_0")) uv = glb_.numbers(from.at("TEXCOORD_0").get<std::size_t>(), "VEC2");
    const std::size_t count = at.size() / 3;
    if (count == 0 || normal.size() != at.size() || (!uv.empty() && uv.size() != count * 2)) {
      throw BadModel("a malha tem listas de tamanhos diferentes");
    }
    // A direção da superfície estica ao contrário da posição.
    const Vec3 x{place[0][0], place[1][0], place[2][0]};
    const Vec3 y{place[0][1], place[1][1], place[2][1]};
    const Vec3 z{place[0][2], place[1][2], place[2][2]};
    const auto lean = [](Vec3 axis) { return axis * (1 / std::max(dot(axis, axis), 1e-12F)); };
    ModelPart part;
    part.vertices.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
      const Vec3 p = vecOf(&at[i * 3]);
      const Vec3 n = vecOf(&normal[i * 3]);
      part.vertices.push_back(
          {.at = x * p.x + y * p.y + z * p.z + Vec3{place[0][3], place[1][3], place[2][3]},
           .u = uv.empty() ? 0 : uv[i * 2],
           .normal = normalized(lean(x) * n.x + lean(y) * n.y + lean(z) * n.z),
           .v = uv.empty() ? 0 : uv[(i * 2) + 1]});
    }
    // No glTF a imagem se repete, a não ser que o arquivo diga outra coisa; dentro de 0 a 1 não faz
    // diferença.
    part.repeats = std::ranges::any_of(uv, [](float at) { return at < -0.001F || at > 1.001F; });
    part.indices = glb_.integers(piece.at("indices").get<std::size_t>(), "SCALAR");
    if (part.indices.empty() || part.indices.size() % 3 != 0 ||
        std::ranges::any_of(part.indices, [count](std::uint32_t i) { return i >= count; })) {
      throw BadModel("um triângulo usa um vértice que não existe");
    }
    return part;
  }

  [[nodiscard]] std::vector<Hold> readHolds(const Json& from, std::size_t count) const {
    if (from.contains("JOINTS_1")) throw BadModel("cada vértice pode seguir até quatro ossos");
    const auto joints = glb_.integers(from.at("JOINTS_0").get<std::size_t>(), "VEC4");
    const auto weights = glb_.numbers(from.at("WEIGHTS_0").get<std::size_t>(), "VEC4");
    if (joints.size() != count * 4 || weights.size() != count * 4) throw BadModel("faltam pesos na malha");
    std::vector<Hold> out(count);
    for (std::size_t i = 0; i < count; ++i) {
      float sum = 0;
      for (std::size_t k = 0; k < 4; ++k) sum += weights[(i * 4) + k];
      if (!(sum > 0.01F && std::isfinite(sum))) throw BadModel("um vértice não segue osso nenhum");
      for (std::size_t k = 0; k < 4; ++k) {
        const std::uint32_t joint = joints[(i * 4) + k];
        const float weight = std::clamp(weights[(i * 4) + k] / sum, 0.0F, 1.0F);
        if (joint >= order_.size()) throw BadModel("um vértice segue um osso que não existe");
        out[i].joints.at(k) = static_cast<std::uint16_t>(order_[joint]);
        out[i].weights.at(k) = static_cast<std::uint16_t>(std::lround(weight * 65535));
      }
    }
    return out;
  }

  [[nodiscard]] std::optional<std::size_t> imageOf(const Json& json, const char* name) const {
    const auto found = json.find(name);
    if (found == json.end()) return std::nullopt;
    const auto image =
        glb_.item("textures", found->at("index").get<std::size_t>()).at("source").get<std::size_t>();
    const Json& file = glb_.item("images", image);
    if (file.value("mimeType", std::string()) != "image/png") throw BadModel("as imagens precisam ser PNG");
    return image;
  }

  void readMaterial(const Json& piece, ModelPart& part) const {
    if (!piece.contains("material")) return;
    const Json& material = glb_.item("materials", piece.at("material").get<std::size_t>());
    part.relief = imageOf(material, "normalTexture");
    if (const auto extras = material.find("extras"); extras != material.end()) {
      part.soft = std::clamp(extras->value("soft", 0.0F), 0.0F, 1.0F);
    }
    const auto surface = material.find("pbrMetallicRoughness");
    if (surface == material.end()) return;
    part.image = imageOf(*surface, "baseColorTexture");
    part.tint = vecOf(list<4>(*surface, "baseColorFactor", {1, 1, 1, 1}).data());
    part.finish = imageOf(*surface, "metallicRoughnessTexture");
    part.gloss = 1 - std::clamp(surface->value("roughnessFactor", 1.0F), 0.0F, 1.0F);
    part.metal = std::clamp(surface->value("metallicFactor", 1.0F), 0.0F, 1.0F);
  }

  // Os valores de um canal em cada quadro de Clip, um a um para put(quadro, valores, seguinte, parte).
  template <class Put>
  void eachFrame(const Json& sampler, const char* type, std::size_t width, std::size_t frames,
                 Put put) const {
    const auto times = glb_.numbers(sampler.at("input").get<std::size_t>(), "SCALAR");
    const auto values = glb_.numbers(sampler.at("output").get<std::size_t>(), type);
    const std::string how = sampler.value("interpolation", std::string("LINEAR"));
    if (how != "LINEAR" && how != "STEP")
      throw BadModel("exporte os movimentos com quadros simples, sem curvas");
    if (times.empty() || values.size() != times.size() * width)
      throw BadModel("um movimento está incompleto");
    std::size_t next = 0;
    for (std::size_t f = 0; f < frames; ++f) {
      const float now = static_cast<float>(f) / Clip::rate;
      while (next < times.size() && times[next] <= now) ++next;
      const std::size_t b = std::min(next, times.size() - 1);
      const std::size_t a = next == 0 ? 0 : next - 1;
      const float gap = times[b] - times[a];
      const float part = gap > 0 && how == "LINEAR" ? std::clamp((now - times[a]) / gap, 0.0F, 1.0F) : 0;
      put(f, &values[a * width], &values[b * width], part);
    }
  }

  void readClip(const Json& json) {
    if (out_.joints.empty()) return;
    float seconds = 0;
    for (const Json& sampler : json.at("samplers")) {
      const auto times = glb_.numbers(sampler.at("input").get<std::size_t>(), "SCALAR");
      if (!times.empty()) seconds = std::max(seconds, times.back());
    }
    if (!(seconds <= maxSeconds)) throw BadModel("um movimento passa de dois minutos");
    Clip clip{.name = json.value("name", std::string()),
              .frames = static_cast<std::size_t>(std::lround(seconds * Clip::rate)) + 1,
              .keys = {}};
    const std::size_t width = out_.joints.size();
    clip.keys.reserve(clip.frames * width);
    for (std::size_t f = 0; f < clip.frames; ++f) {
      for (const Joint& joint : out_.joints) clip.keys.push_back(joint.rest);
    }
    for (const Json& channel : json.at("channels")) {
      const Json& target = channel.at("target");
      const std::size_t node = target.value("node", none);
      if (node >= jointOfNode_.size() || jointOfNode_[node] == none) continue;
      const std::size_t joint = jointOfNode_[node];
      const Json& sampler = json.at("samplers").at(channel.at("sampler").get<std::size_t>());
      const auto path = target.at("path").get<std::string>();
      if (path == "rotation") {
        eachFrame(
            sampler, "VEC4", 4, clip.frames, [&](std::size_t f, const float* a, const float* b, float t) {
              clip.keys[(f * width) + joint].turn =
                  mix(normalized(Quat{a[0], a[1], a[2], a[3]}), normalized(Quat{b[0], b[1], b[2], b[3]}), t);
            });
      } else if (path == "translation") {
        eachFrame(sampler, "VEC3", 3, clip.frames,
                  [&](std::size_t f, const float* a, const float* b, float t) {
                    clip.keys[(f * width) + joint].at = vecOf(a) + (vecOf(b) - vecOf(a)) * t;
                  });
      }
    }
    out_.clips.push_back(std::move(clip));
  }

  Glb glb_;
  std::vector<Node> nodes_;
  std::vector<std::size_t> jointOfNode_;  // o lugar em joints de cada objeto do arquivo
  std::vector<std::size_t> order_;        // e de cada osso, na ordem em que os vértices os citam
  ModelFile out_;
};

}  // namespace

Result<ModelFile> readModel(std::string_view file) {
  try {
    return Reader(file).read();
  } catch (const BadModel& error) {
    return std::unexpected(Error{error.what()});
  } catch (const Json::exception& error) {
    return std::unexpected(Error{std::format("o modelo está incompleto ({})", error.what())});
  }
}

}  // namespace adam
