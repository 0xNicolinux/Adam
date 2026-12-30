#pragma once
#include <cstdint>
#include <stdexcept>
#include <string_view>

#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// Acesso aos campos dos componentes da engine, que existem em todo jogo.
[[nodiscard]] inline std::uint32_t engineField(const World& world, std::string_view name) {
  const auto field = world.schema().field(name);
  if (!field) throw std::logic_error("faltam os componentes da engine");
  return *field;
}
[[nodiscard]] inline std::uint32_t engineComponent(const World& world, std::string_view name) {
  const auto component = world.schema().component(name);
  if (!component) throw std::logic_error("faltam os componentes da engine");
  return *component;
}

// Os campos de um objeto, pelo nome, só para ler.
class EntityView {
 public:
  EntityView(const World& world, EntityId id) : world_(world), id_(id) {}

  [[nodiscard]] EntityId id() const { return id_; }
  [[nodiscard]] bool has(std::string_view component) const {
    return world_.has(id_, engineComponent(world_, component));
  }
  template <class T>
  [[nodiscard]] T get(std::string_view name) const {
    return world_.read<T>(id_, engineField(world_, name));
  }
  [[nodiscard]] double number(std::string_view name) const { return get<double>(name); }
  [[nodiscard]] Vec3 vector(std::string_view name) const { return get<Vec3>(name); }
  [[nodiscard]] std::string_view text(std::string_view name) const { return world_.text(get<TextId>(name)); }

 private:
  const World& world_;
  EntityId id_;
};

// E para escrever.
class EntityFields : public EntityView {
 public:
  EntityFields(World& world, EntityId id) : EntityView(world, id), writes_(world) {}

  template <class T>
  void set(std::string_view name, const T& value) {
    writes_.write(id(), engineField(writes_, name), value);
  }
  // Um texto da engine ou de um arquivo do jogo, sempre curto o bastante para a foto.
  void setText(std::string_view name, std::string_view value) {
    const auto text = writes_.text(value);
    if (!text) throw std::length_error("texto comprido demais");
    set(name, *text);
  }

 private:
  World& writes_;
};

}  // namespace adam
