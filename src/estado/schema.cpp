#include "estado/schema.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/hash.hpp"

namespace adam {

namespace {

constexpr std::array<std::string_view, 5> typeNames = {"number", "boolean", "vector", "entity", "string"};

std::optional<Value> emptyOf(std::string_view type) {
  const std::array<Value, 5> empty = {0.0, false, Vec3{}, EntityId{}, std::string()};
  const auto found = std::ranges::find(typeNames, type);
  if (found == typeNames.end()) return std::nullopt;
  return empty.at(static_cast<std::size_t>(found - typeNames.begin()));
}

}  // namespace

std::string_view typeName(FieldType type) { return typeNames.at(static_cast<std::size_t>(type)); }

std::size_t typeSize(FieldType type) {
  constexpr std::array<std::size_t, 5> sizes = {sizeof(double), 1, sizeof(Vec3), sizeof(EntityId),
                                                sizeof(TextId)};
  return sizes.at(static_cast<std::size_t>(type));
}

Result<Schema> Schema::build(std::vector<ComponentSpec> components) {
  if (components.size() > maxComponents) {
    return std::unexpected(
        Error{std::format("{} componentes; o máximo é {}", components.size(), maxComponents)});
  }
  std::ranges::sort(components, {}, &ComponentSpec::name);
  Schema schema;
  std::string& signature = schema.signature_;
  for (ComponentSpec& spec : components) {
    if (!schema.components_.empty() && schema.components_.back() == spec.name) {
      return std::unexpected(Error{std::format("componente repetido: {}", spec.name)});
    }
    const auto index = static_cast<std::uint32_t>(schema.components_.size());
    signature += std::format("{}\n", spec.name);
    std::ranges::sort(spec.fields, {}, &FieldSpec::name);
    for (FieldSpec& field : spec.fields) {
      if (const auto other = schema.field(field.name)) {
        return std::unexpected(Error{std::format(
            "o campo {} está em {} e em {}. Cada nome de campo só pode existir uma vez", field.name,
            index == schema.fields_[*other].component ? spec.name
                                                      : schema.components_[schema.fields_[*other].component],
            spec.name)});
      }
      schema.places_.emplace(field.name, static_cast<std::uint32_t>(schema.fields_.size()));
      schema.fields_.push_back({std::move(field.name), std::move(field.initial), index});
      signature +=
          std::format(" {}:{}\n", schema.fields_.back().name, typeName(schema.fields_.back().type()));
    }
    schema.components_.push_back(std::move(spec.name));
  }
  if (schema.fields_.size() > maxFields) {
    return std::unexpected(Error{std::format("{} campos; o máximo é {}", schema.fields_.size(), maxFields)});
  }
  for (const Field& field : schema.fields_) schema.keys_.push_back({field.component, field.type()});
  for (std::uint32_t i = 0; i < components.size(); ++i) {
    schema.needs_.push_back(1ULL << i);
    if (components[i].needs.empty()) continue;
    const auto needed = schema.component(components[i].needs);
    if (!needed) return std::unexpected(Error{std::format("falta o componente {}", components[i].needs)});
    schema.needs_.back() |= 1ULL << *needed;
  }
  schema.hash_ = hashBytes(std::as_bytes(std::span(signature)));
  return schema;
}

Result<Schema> Schema::read(std::string_view signature) {
  const auto wrong = [] { return std::unexpected(Error{"a lista de componentes está estragada"}); };
  std::vector<ComponentSpec> components;
  for (std::string_view rest = signature; !rest.empty();) {
    const std::size_t end = rest.find('\n');
    if (end == std::string_view::npos) return wrong();
    const std::string_view line = rest.substr(0, end);
    rest.remove_prefix(end + 1);
    if (!line.starts_with(' ')) {
      components.push_back({.name = std::string(line), .fields = {}});
      continue;
    }
    const std::size_t colon = line.find(':');
    if (components.empty() || colon == std::string_view::npos) return wrong();
    auto empty = emptyOf(line.substr(colon + 1));
    if (!empty) return wrong();
    components.back().fields.push_back({std::string(line.substr(1, colon - 1)), *std::move(empty)});
  }
  auto schema = build(std::move(components));
  if (!schema || schema->signature() != signature) return wrong();
  return schema;
}

std::optional<std::uint32_t> Schema::component(std::string_view name) const {
  const auto found = std::ranges::lower_bound(components_, name);
  if (found == components_.end() || *found != name) return std::nullopt;
  return static_cast<std::uint32_t>(found - components_.begin());
}

std::optional<std::uint32_t> Schema::field(std::string_view name) const {
  const auto found = places_.find(name);
  if (found == places_.end()) return std::nullopt;
  return found->second;
}

}  // namespace adam
