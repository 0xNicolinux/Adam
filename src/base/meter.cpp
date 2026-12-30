#include "base/meter.hpp"

#include <algorithm>
#include <string>
#include <string_view>

namespace adam {

void Meter::add(std::string_view name, double milliseconds) {
  auto cost = std::ranges::find(costs_, name, &Cost::name);
  if (cost == costs_.end()) {
    costs_.push_back({.name = std::string(name), .recent = milliseconds});
    cost = costs_.end() - 1;
  }
  cost->all += milliseconds;
  cost->recent += (milliseconds - cost->recent) / 30;
  ++cost->times;
}

}  // namespace adam
