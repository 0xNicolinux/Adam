#include "base/error.hpp"

#include <format>
#include <string>

namespace adam {

std::string Error::text() const {
  if (file.empty()) return message;
  if (line <= 0) return std::format("{}: {}", file, message);
  return std::format("{}:{}: {}", file, line, message);
}

}  // namespace adam
