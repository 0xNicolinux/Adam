#include "app/inspector.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/navigator.hpp"
#include "app/picture.hpp"
#include "base/meter.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "gpu/types.hpp"
#include "interface/interface.hpp"
#include "jogo/game.hpp"
#include "jogo/places.hpp"
#include "plataforma/buttons.hpp"
#include "plataforma/window.hpp"

namespace adam {
namespace {

constexpr std::size_t mostRows = 200;

// Um toque que é do painel: o jogo não o vê.
bool taken(const std::string& key) {
  if (Buttons::value(key) < 0.5F) return false;
  Buttons::mute(key);
  return true;
}

std::string inMs(double milliseconds) { return std::format("{:.2f} ms", milliseconds); }

double add(std::vector<Inspected::Row>& to, const Meter& meter) {
  double all = 0;
  for (const Meter::Cost& cost : meter.costs()) {
    to.push_back({.name = cost.name, .value = inMs(cost.recent)});
    all += cost.recent;
  }
  return all;
}

}  // namespace

void Inspector::handle(Picture& picture, Window& window) {
  Interface& screens = picture.screens();
  if (taken("F1")) {
    open_ = !open_;
    paused_ = paused_ && open_;
    stale_ = true;
    if (!open_) screens.inspect(nullptr);
  }
  restart_ = taken("F5");
  if (!open_) return;
  if (taken("F2")) paused_ = !paused_, stale_ = true;
  if (taken("F3")) paused_ = oneStep_ = stale_ = true;
  std::optional<std::array<float, 2>> at;
  if (const auto pointer = Buttons::pointer())
    at = {pointer->x * window.density(), pointer->y * window.density()};
  if (screens.touchInspector(at, Buttons::held("mouse:left"), Buttons::wheel())) {
    Buttons::mute("mouse:left");
    Buttons::forgetWheel();
  }
  writeTo(screens, window);
  InspectorAsk ask = screens.askInspector();
  if (ask.picked && *ask.picked < rows_.size()) chosen_ = rows_[*ask.picked], stale_ = true;
  if (ask.filter != filter_) filter_ = std::move(ask.filter), stale_ = true;
}

void Inspector::show(const Game& game, Picture& picture) {
  if (!open_) return;
  // Dez vezes por segundo: mais do que isso ninguém lê.
  const auto now = std::chrono::steady_clock::now();
  if (!std::exchange(stale_, false) && now - shown_ < std::chrono::milliseconds(100)) return;
  shown_ = now;
  const World& world = game.world();
  if (!chosen_) chosen_ = findObject(world, wanted_);
  view_.head = std::format("quadro {}{}", world.frame(), paused_ ? "  ·  em pausa" : "");
  view_.costs.assign({{.name = "processador"}});
  const double step = add(view_.costs, game.meter());
  view_.costs.push_back({.name = "um passo, ao todo", .value = inMs(step)});
  add(view_.costs, picture.meter());
  view_.costs.push_back({.name = "placa"});
  double all = 0;
  for (const PassTime& pass : picture.passes()) {
    view_.costs.push_back({.name = pass.name, .value = inMs(pass.recent)});
    all += pass.recent;
  }
  view_.costs.push_back({.name = "um quadro, ao todo", .value = inMs(all)});
  view_.costs.push_back({.name = "escala", .value = std::format("{:.0f}%", picture.scale() * 100)});
  view_.costs.push_back({.name = "modelos e imagens", .value = std::format("{:.0f} MB", picture.held())});
  fillObjects(world);
  fillFields(world);
  picture.screens().inspect(&view_);
}

void Inspector::fillObjects(const World& world) {
  view_.objects.clear();
  rows_.clear();
  std::vector<EntityId> all;
  world.each(0, all);
  std::size_t more = 0;
  for (const EntityId id : all) {
    std::string name = nameOf(world, id);
    if (!name.starts_with('#')) name = std::format("#{} {}", id.slot, name);
    std::string has;
    const auto& components = world.schema().components();
    for (std::uint32_t i = 0; i < components.size(); ++i) {
      const std::string& component = components[i];
      if (component == "place" || component == "piece" || !world.has(id, i)) continue;
      has += (has.empty() ? "" : ", ") + component;
    }
    if (id == world.state()) has.clear();  // tem quase todos
    if (!name.contains(filter_) && !has.contains(filter_)) continue;
    if (rows_.size() == mostRows) {
      ++more;
      continue;
    }
    rows_.push_back(id);
    view_.objects.push_back({.name = std::move(name), .value = std::move(has), .chosen = id == chosen_});
  }
  if (more > 0) view_.objects.push_back({.name = std::format("e mais {}: use o filtro acima", more)});
}

void Inspector::fillFields(const World& world) {
  view_.fields.clear();
  if (!chosen_ || !world.alive(*chosen_)) return;
  std::vector<Listed> components = listed(world, *chosen_);
  // O que é do jogo vem antes do que é da engine.
  std::ranges::stable_partition(components, [](const Listed& one) { return one.component == "state"; });
  for (Listed& component : components) {
    view_.fields.push_back({.name = std::move(component.component)});
    for (auto& [name, value] : component.fields)
      view_.fields.push_back({.name = std::move(name), .value = std::move(value)});
  }
}

}  // namespace adam
