#include "jogo/glb.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace adam {
namespace {

using Json = nlohmann::json;

template <class T>
T readAt(std::string_view bytes, std::size_t at) {
  if (at > bytes.size() || bytes.size() - at < sizeof(T)) throw BadModel("o arquivo termina antes da hora");
  T value;
  std::memcpy(&value, bytes.data() + at, sizeof(T));
  return value;
}

std::string_view cut(std::string_view bytes, std::size_t at, std::size_t size) {
  if (at > bytes.size() || bytes.size() - at < size) throw BadModel("o arquivo termina antes da hora");
  return bytes.substr(at, size);
}

std::size_t widthOf(std::string_view type) {
  for (const auto& [name, width] : {std::pair<std::string_view, std::size_t>{"SCALAR", 1},
                                    {"VEC2", 2},
                                    {"VEC3", 3},
                                    {"VEC4", 4},
                                    {"MAT4", 16}}) {
    if (type == name) return width;
  }
  throw BadModel(std::format("tipo de número desconhecido: {}", type));
}

enum Kind : std::uint16_t { byte = 5121, half = 5123, whole = 5125, real = 5126 };

}  // namespace

// Onde estão os números de um accessor.
struct Glb::Column {
  std::string_view bytes;
  std::size_t count = 0, width = 0, stride = 0, size = 0;
  int kind = 0;
  bool portion = false;  // um inteiro que vale de 0 a 1

  template <class Take>
  void each(Take take) const {
    for (std::size_t i = 0; i < count; ++i) {
      for (std::size_t c = 0; c < width; ++c) take((i * stride) + (c * size));
    }
  }
};

Glb::Glb(std::string_view file) {
  constexpr std::uint32_t magic = 0x46546C67;
  constexpr std::uint32_t text = 0x4E4F534A;
  constexpr std::uint32_t binary = 0x004E4942;
  if (file.size() < 12 || readAt<std::uint32_t>(file, 0) != magic) throw BadModel("não é um arquivo .glb");
  if (readAt<std::uint32_t>(file, 4) != 2) throw BadModel("só leio glTF 2.0");
  std::string_view description;
  for (std::size_t at = 12; at < file.size();) {
    const auto size = readAt<std::uint32_t>(file, at);
    const auto kind = readAt<std::uint32_t>(file, at + 4);
    const std::string_view body = cut(file, at + 8, size);
    if (kind == text) description = body;
    if (kind == binary && bytes_.empty()) bytes_ = body;
    at += 8 + std::size_t{size};
  }
  json_ = Json::parse(description, nullptr, false);
  if (!json_.is_object()) throw BadModel("a descrição do modelo está estragada");
  // Uma extensão obrigatória muda o significado do resto.
  if (const auto needs = json_.find("extensionsRequired"); needs != json_.end() && !needs->empty()) {
    throw BadModel(std::format("não conheço a extensão {}", needs->at(0).get<std::string>()));
  }
}

const Json& Glb::item(const char* list, std::size_t index) const {
  const Json& items = json_.at(list);
  if (!items.is_array() || index >= items.size()) throw BadModel(std::format("não há {} {}", list, index));
  return items[index];
}

std::string_view Glb::view(std::size_t index) const {
  const Json& json = item("bufferViews", index);
  if (json.at("buffer").get<std::size_t>() != 0) throw BadModel("os dados precisam estar no próprio arquivo");
  return cut(bytes_, json.value("byteOffset", std::size_t{0}), json.at("byteLength").get<std::size_t>());
}

Glb::Column Glb::column(std::size_t accessor, std::string_view type) const {
  const Json& json = item("accessors", accessor);
  if (json.contains("sparse")) throw BadModel("não leio dados esparsos");
  if (json.at("type").get<std::string>() != type) {
    throw BadModel(std::format("esperava {} e veio {}", type, json.at("type").get<std::string>()));
  }
  Column out;
  out.count = json.at("count").get<std::size_t>();
  out.width = widthOf(type);
  out.kind = json.at("componentType").get<int>();
  out.portion = json.value("normalized", false);
  out.size = out.kind == byte ? 1 : out.kind == half ? 2 : out.kind == whole || out.kind == real ? 4 : 0;
  if (out.size == 0) throw BadModel(std::format("tipo de número desconhecido: {}", out.kind));
  const auto where = json.at("bufferView").get<std::size_t>();
  const std::string_view all = view(where);
  const std::size_t start = json.value("byteOffset", std::size_t{0});
  out.stride = item("bufferViews", where).value("byteStride", out.width * out.size);
  // Limites antes das contas, para elas não darem a volta.
  if (out.stride == 0 || out.stride > 255 || start > all.size() || out.count > all.size()) {
    throw BadModel("o arquivo termina antes da hora");
  }
  const std::size_t needed = out.count == 0 ? 0 : ((out.count - 1) * out.stride) + (out.width * out.size);
  out.bytes = cut(all, start, needed);
  return out;
}

std::vector<float> Glb::numbers(std::size_t accessor, std::string_view type) const {
  const Column column = this->column(accessor, type);
  if (column.kind != real && !column.portion) throw BadModel("esperava números com vírgula");
  std::vector<float> out;
  out.reserve(column.count * column.width);
  column.each([&](std::size_t at) {
    if (column.kind == real) {
      out.push_back(readAt<float>(column.bytes, at));
    } else if (column.kind == byte) {
      out.push_back(static_cast<float>(readAt<std::uint8_t>(column.bytes, at)) / 255);
    } else if (column.kind == half) {
      out.push_back(static_cast<float>(readAt<std::uint16_t>(column.bytes, at)) / 65535);
    } else {
      throw BadModel("esperava números com vírgula");
    }
  });
  return out;
}

std::vector<std::uint32_t> Glb::integers(std::size_t accessor, std::string_view type) const {
  const Column column = this->column(accessor, type);
  if (column.kind == real || column.portion) throw BadModel("esperava números inteiros");
  std::vector<std::uint32_t> out;
  out.reserve(column.count * column.width);
  column.each([&](std::size_t at) {
    if (column.kind == byte) {
      out.push_back(readAt<std::uint8_t>(column.bytes, at));
    } else if (column.kind == half) {
      out.push_back(readAt<std::uint16_t>(column.bytes, at));
    } else {
      out.push_back(readAt<std::uint32_t>(column.bytes, at));
    }
  });
  return out;
}

}  // namespace adam
