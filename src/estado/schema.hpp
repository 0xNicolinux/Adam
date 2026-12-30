#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include "base/error.hpp"

namespace adam {

struct Vec3 {
  float x = 0, y = 0, z = 0;
  bool operator==(const Vec3&) const = default;
};

// Referência a um objeto. A geração muda quando o objeto é destruído, então uma referência
// guardada nunca aponta para outro que ocupou o mesmo lugar. Geração ímpar = objeto vivo.
struct EntityId {
  std::uint32_t slot = 0, generation = 0;
  bool operator==(const EntityId&) const = default;
};

// O texto fica numa tabela do mundo; a coluna guarda só o número dele.
struct TextId {
  std::uint32_t index = 0;
};

// Na ordem de FieldType.
using Value = std::variant<double, bool, Vec3, EntityId, std::string>;
enum class FieldType : std::uint8_t { number, boolean, vector, entity, text };

[[nodiscard]] std::string_view typeName(FieldType type);
[[nodiscard]] std::size_t typeSize(FieldType type);

struct FieldSpec {
  std::string name;
  Value initial;
};

struct ComponentSpec {
  std::string name;
  std::vector<FieldSpec> fields;
  std::string needs = {};  // componente que vem junto com este
};

struct Field {
  std::string name;
  Value initial;
  std::uint32_t component = 0;
  [[nodiscard]] FieldType type() const { return static_cast<FieldType>(initial.index()); }
};

// O que cada acesso a um campo consulta, sem o nome nem o valor inicial, para caber no cache.
struct FieldKey {
  std::uint32_t component;
  FieldType type;
};

// Os componentes de um jogo. Tudo fica em ordem alfabética: a ordem do arquivo não importa.
class Schema {
 public:
  static constexpr std::size_t maxComponents = 64;
  static constexpr std::size_t maxFields = 1024;
  // Componente de um objeto só, que existe desde o começo: placar, fase, tempo.
  static constexpr std::string_view stateName = "state";

  static Result<Schema> build(std::vector<ComponentSpec> components);
  // De volta de signature(). Os valores iniciais ficam vazios.
  static Result<Schema> read(std::string_view signature);

  [[nodiscard]] const std::vector<std::string>& components() const { return components_; }
  [[nodiscard]] const std::vector<Field>& fields() const { return fields_; }
  [[nodiscard]] FieldKey key(std::uint32_t field) const { return keys_[field]; }
  [[nodiscard]] std::optional<std::uint32_t> component(std::string_view name) const;
  [[nodiscard]] std::optional<std::uint32_t> field(std::string_view name) const;
  // O componente e os que vêm com ele, um bit para cada.
  [[nodiscard]] std::uint64_t withNeeds(std::uint32_t component) const { return needs_[component]; }
  // Muda com nomes e tipos, não com valores iniciais.
  [[nodiscard]] std::uint64_t hash() const { return hash_; }
  // Um nome de componente por linha e, abaixo de cada um, " campo:tipo".
  [[nodiscard]] const std::string& signature() const { return signature_; }

 private:
  struct Hash {
    using is_transparent = void;
    std::size_t operator()(std::string_view name) const { return std::hash<std::string_view>{}(name); }
  };

  std::vector<std::string> components_;
  std::vector<std::uint64_t> needs_;
  std::vector<Field> fields_;
  std::vector<FieldKey> keys_;
  // De um nome ao número dele. Só para procurar: a ordem daqui muda de uma máquina para outra.
  std::unordered_map<std::string, std::uint32_t, Hash, std::equal_to<>> places_;
  std::uint64_t hash_ = 0;
  std::string signature_;
};

}  // namespace adam
