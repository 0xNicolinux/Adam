#include "base/compiled.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace adam {
namespace {

// O zero no começo não aparece em um arquivo de texto.
constexpr std::string_view mark{"\0adam luau 1\n", 13};
constexpr std::size_t noteStart = mark.size() + sizeof(std::uint32_t);

std::uint32_t noteSize(std::string_view compiled) {
  std::uint32_t size = 0;
  std::memcpy(&size, compiled.data() + mark.size(), sizeof(size));
  return size;
}

}  // namespace

std::string joinCompiled(std::string_view code, std::string_view note) {
  const auto size = static_cast<std::uint32_t>(note.size());
  std::string out(mark);
  out.append(reinterpret_cast<const char*>(&size), sizeof(size));
  out += note;
  out += code;
  return out;
}

bool isCompiled(std::string_view text) { return text.size() >= noteStart && text.starts_with(mark); }

std::string_view noteOf(std::string_view compiled) { return compiled.substr(noteStart, noteSize(compiled)); }

std::string_view codeOf(std::string_view compiled) {
  const std::size_t start = noteStart + noteSize(compiled);
  return start < compiled.size() ? compiled.substr(start) : std::string_view();
}

}  // namespace adam
