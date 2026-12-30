#include "jogo/hit_pause.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <variant>

#include "estado/schema.hpp"
#include "estado/services.hpp"
#include "estado/world.hpp"
#include "script/script.hpp"

namespace adam {
namespace {

constexpr double stepTime = 1.0 / 60;
constexpr double longest = 2;  // uma conta errada das regras não pode travar o jogo

// Chama visit para cada nome da lista, que os separa com espaço.
template <class Visit>
void eachName(std::string_view list, Visit visit) {
  while (!list.empty()) {
    const std::size_t end = std::min(list.find(' '), list.size());
    if (end > 0) visit(std::string(list.substr(0, end)));
    list.remove_prefix(std::min(end + 1, list.size()));
  }
}

void setState(World& world, std::string_view name, const Value& value) {
  if (const auto field = world.schema().field(name)) (void)world.set(world.state(), *field, value);
}

}  // namespace

bool holdsForHit(World& world, const Input& input) {
  const double left = std::min(stateField<double>(world, "hitPause"), longest);
  // Menos de meio passo já não aparece.
  if (!(left > stepTime / 2)) return false;
  setState(world, "hitPause", std::max(left - stepTime, 0.0));
  std::string taps = stateText(world, "hitPauseTaps");
  for (const auto& [action, value] : input) {
    const bool* const pressed = std::get_if<bool>(&value);
    if (pressed == nullptr || !*pressed) continue;
    bool known = false;
    eachName(taps, [&](const std::string& name) { known |= name == action; });
    if (!known) taps += action + " ";
  }
  setState(world, "hitPauseTaps", taps);
  return true;
}

Input afterHit(World& world, const Input& input) {
  Input out = input;
  const std::string taps = stateText(world, "hitPauseTaps");
  if (taps.empty()) return out;
  eachName(taps, [&](const std::string& name) { out.insert_or_assign(name, true); });
  setState(world, "hitPauseTaps", std::string());
  return out;
}

}  // namespace adam
