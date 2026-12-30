#include "interface/model.hpp"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataTypes.h>
#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

// O RmlUi só aceita estes nomes. Um componente com outro existe, mas não aparece nos documentos.
bool usable(const std::string& name) {
  constexpr std::array<std::string_view, 7> taken = {"it",    "it_index", "ev",     "true",
                                                     "false", "size",     "literal"};
  const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
  return letter(name.front()) && !std::ranges::contains(taken, name) &&
         std::ranges::all_of(name, [&](char c) { return letter(c) || c == '_' || (c >= '0' && c <= '9'); });
}

}  // namespace

// Um campo de um objeto que já não existe, ou de um componente que ele não tem: vazio, sem reclamar.
class Model::Nothing final : public Rml::VariableDefinition {
 public:
  Nothing() : VariableDefinition(Rml::DataVariableType::Struct) {}
  bool Get(void* /*ptr*/, Rml::Variant& out) override {
    out = Rml::String();
    return true;
  }
  Rml::DataVariable Child(void* /*ptr*/, const Rml::DataAddressEntry& /*address*/) override {
    return {this, nullptr};
  }
};

// Uma linha que a lista acaba de perder ainda é consultada uma última vez: os números dela valem 0, para que
// um estilo como 'rotate(' + s.turn + 'deg)' continue válido até ela sumir da tela.
class Model::Gone final : public Rml::VariableDefinition {
 public:
  explicit Gone(const Model& model) : VariableDefinition(Rml::DataVariableType::Struct), model_(model) {}
  bool Get(void* ptr, Rml::Variant& out) override {
    out = ptr == nullptr ? Rml::Variant(Rml::String()) : Rml::Variant(0);
    return true;
  }
  Rml::DataVariable Child(void* ptr, const Rml::DataAddressEntry& address) override {
    const Schema& schema = model_.world_->schema();
    const auto index = schema.field(address.name);
    const bool number = ptr != nullptr || (index && schema.key(*index).type != FieldType::text &&
                                           schema.key(*index).type != FieldType::entity);
    return {this, number ? this : nullptr};
  }

 private:
  const Model& model_;
};

class Model::Scalar final : public Rml::VariableDefinition {
 public:
  Scalar(const Model& model, std::uint32_t field)
      : VariableDefinition(Rml::DataVariableType::Scalar), model_(model), field_(field) {}
  bool Get(void* ptr, Rml::Variant& out) override {
    const World& world = *model_.world_;
    const EntityId id = *static_cast<const EntityId*>(ptr);
    switch (world.schema().key(field_).type) {
      case FieldType::number:
        out = world.read<double>(id, field_);
        return true;
      case FieldType::boolean:
        out = world.read<bool>(id, field_);
        return true;
      default:
        out = Rml::String(world.text(world.read<TextId>(id, field_)));
        return true;
    }
  }

 private:
  const Model& model_;
  std::uint32_t field_;
};

class Model::Vector final : public Rml::VariableDefinition {
 public:
  // axis: 0, 1 ou 2; sem ele, o vetor inteiro.
  Vector(const Model& model, std::uint32_t field, int axis = -1)
      : VariableDefinition(axis < 0 ? Rml::DataVariableType::Struct : Rml::DataVariableType::Scalar),
        model_(model),
        field_(field),
        axis_(axis) {
    if (axis >= 0) return;
    for (int i = 0; i < 3; ++i) axes_.push_back(std::make_unique<Vector>(model, field, i));
  }
  bool Get(void* ptr, Rml::Variant& out) override {
    const Vec3 v = model_.world_->read<Vec3>(*static_cast<const EntityId*>(ptr), field_);
    out = axis_ == 0 ? v.x : axis_ == 1 ? v.y : v.z;
    return axis_ >= 0;
  }
  Rml::DataVariable Child(void* ptr, const Rml::DataAddressEntry& address) override {
    const std::string& name = address.name;
    if (axis_ < 0 && name.size() == 1 && name[0] >= 'x' && name[0] <= 'z') {
      return {axes_[static_cast<std::size_t>(name[0] - 'x')].get(), ptr};
    }
    Rml::Log::Message(Rml::Log::LT_ERROR, "um vetor tem x, y e z, e não %s", name.c_str());
    return {};
  }

 private:
  const Model& model_;
  std::uint32_t field_;
  int axis_;
  std::vector<std::unique_ptr<Vector>> axes_;
};

class Model::Entity final : public Rml::VariableDefinition {
 public:
  explicit Entity(Model& model) : VariableDefinition(Rml::DataVariableType::Struct), model_(model) {}
  // Em data-if="state.target", vale se ele existe.
  bool Get(void* /*ptr*/, Rml::Variant& out) override {
    out = true;
    return true;
  }
  Rml::DataVariable Child(void* ptr, const Rml::DataAddressEntry& address) override {
    return model_.field(*static_cast<const EntityId*>(ptr), address.name);
  }

 private:
  Model& model_;
};

class Model::List final : public Rml::VariableDefinition {
 public:
  List(Model& model, std::size_t component)
      : VariableDefinition(Rml::DataVariableType::Array), model_(model), component_(component) {}
  int Size(void* /*ptr*/) override { return static_cast<int>(model_.members(component_).size()); }
  Rml::DataVariable Child(void* /*ptr*/, const Rml::DataAddressEntry& address) override {
    if (address.name == "size") return Rml::MakeLiteralIntVariable(Size(nullptr));
    const auto index = static_cast<std::size_t>(address.index);
    const std::vector<EntityId>& members = model_.members(component_);
    return address.index < 0 || index >= members.size() ? Rml::DataVariable(model_.gone_.get(), nullptr)
                                                        : model_.object(members[index]);
  }

 private:
  Model& model_;
  std::size_t component_;
};

void Model::bind(Rml::DataModelConstructor& to, const Schema& schema) {
  entity_ = std::make_unique<Entity>(*this);
  nothing_ = std::make_unique<Nothing>();
  gone_ = std::make_unique<Gone>(*this);
  for (std::uint32_t i = 0; i < schema.fields().size(); ++i) {
    const FieldType type = schema.key(i).type;
    fields_.push_back(type == FieldType::entity ? nullptr
                      : type == FieldType::vector
                          ? std::unique_ptr<Rml::VariableDefinition>(std::make_unique<Vector>(*this, i))
                          : std::make_unique<Scalar>(*this, i));
  }
  members_.resize(schema.components().size());
  for (std::size_t i = 0; i < members_.size(); ++i) {
    lists_.push_back(std::make_unique<List>(*this, i));
    const std::string& name = schema.components()[i];
    if (name == Schema::stateName || !usable(name)) continue;
    to.BindCustomDataVariable(name, {lists_.back().get(), nullptr});
  }
  // O objeto state é um só: o endereço dele não muda.
  to.BindCustomDataVariable(std::string(Schema::stateName), {entity_.get(), &seen_.emplace_back()});
}

void Model::follow(const World& world) {
  world_ = &world;
  seen_.resize(1);
  seen_.front() = world.state();
  for (auto& members : members_) members.reset();
}

const std::vector<EntityId>& Model::members(std::size_t component) {
  auto& found = members_[component];
  if (!found) world_->each(World::bit(static_cast<std::uint32_t>(component)), found.emplace());
  return *found;
}

Rml::DataVariable Model::object(EntityId id) { return {entity_.get(), &seen_.emplace_back(id)}; }

Rml::DataVariable Model::field(EntityId id, const std::string& name) {
  const Schema& schema = world_->schema();
  const auto index = schema.field(name);
  if (!index) {
    Rml::Log::Message(Rml::Log::LT_ERROR, "não existe o campo %s", name.c_str());
    return {};
  }
  const FieldKey key = schema.key(*index);
  if (!world_->alive(id) || !world_->has(id, key.component)) return {nothing_.get(), nullptr};
  if (key.type != FieldType::entity) return {fields_[*index].get(), &seen_.emplace_back(id)};
  const auto other = world_->read<EntityId>(id, *index);
  return world_->alive(other) ? object(other) : Rml::DataVariable(nothing_.get(), nullptr);
}

}  // namespace adam
