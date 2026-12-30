#include "interface/translator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace adam {
namespace {

// Separador de milhar e vírgula decimal.
struct Marks {
  std::string_view thousands, decimal;
};

Marks marksOf(std::string_view language) {
  constexpr std::array<std::string_view, 7> dots = {"pt", "es", "de", "it", "nl", "id", "tr"};
  constexpr std::array<std::string_view, 9> spaces = {"fr", "ru", "uk", "pl", "cs", "sv", "nb", "fi", "bg"};
  if (std::ranges::contains(dots, language)) return {.thousands = ".", .decimal = ","};
  // Um espaço que não quebra a linha.
  if (std::ranges::contains(spaces, language)) return {.thousands = "\u00A0", .decimal = ","};
  return {.thousands = ",", .decimal = "."};
}

std::string_view baseOf(std::string_view language) { return language.substr(0, language.find('-')); }

bool singular(std::string_view language, double number) {
  const double size = std::abs(number);
  if (language == "fr") return size < 2;
  if (language == "pt") return size >= 1 && size < 2;  // "1,5 onda", mas "0 ondas"
  return size == 1;
}

bool isKey(std::string_view text) {
  return !text.empty() && std::ranges::all_of(text, [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
  });
}

}  // namespace

std::string Translator::translate(std::string_view text, std::optional<std::string>& missing) const {
  if (texts_.phrases.empty()) return std::string(text);
  std::string out;
  while (!text.empty()) {
    const std::size_t next = std::min(text.find('['), text.find("{{"));
    out += text.substr(0, next);
    if (next == std::string_view::npos) break;
    text.remove_prefix(next);
    const bool expression = text[0] == '{';
    const std::size_t end = expression ? text.find("}}") : text.find(']');
    if (end == std::string_view::npos) return out.append(text);
    const std::string_view inside = text.substr(1, end - 1);
    const std::string_view whole = text.substr(0, end + (expression ? 2 : 1));
    text.remove_prefix(whole.size());
    if (expression || !isKey(inside)) {
      out += whole;
      continue;
    }
    const auto found = texts_.phrases.find(inside);
    if (found == texts_.phrases.end() && !missing) missing = std::string(inside);
    out += found == texts_.phrases.end() ? whole : std::string_view(found->second.other);
  }
  return out;
}

std::optional<std::string> Translator::count(std::string_view key, double number) const {
  const auto found = texts_.phrases.find(key);
  if (found == texts_.phrases.end()) return std::nullopt;
  const Phrase& phrase = found->second;
  std::string out =
      !phrase.one.empty() && singular(baseOf(texts_.language), number) ? phrase.one : phrase.other;
  constexpr std::string_view mark = "{n}";
  if (const auto at = out.find(mark); at != std::string::npos) {
    out.replace(at, mark.size(), this->number(number));
  }
  return out;
}

std::string Translator::number(double value, std::optional<int> decimals) const {
  const Marks marks = marksOf(baseOf(texts_.language));
  std::string digits = std::format("{:.{}f}", std::abs(value), std::clamp(decimals.value_or(3), 0, 6));
  if (!decimals) {
    digits.erase(digits.find_last_not_of('0') + 1);
    if (digits.ends_with('.')) digits.pop_back();
  }
  const std::size_t whole = std::min(digits.find('.'), digits.size());
  const bool nothing = digits.find_first_of("123456789") == std::string::npos;
  std::string out = value < 0 && !nothing ? "-" : "";
  for (std::size_t i = 0; i < whole; ++i) {
    if (i > 0 && (whole - i) % 3 == 0) out += marks.thousands;
    out += digits[i];
  }
  if (whole < digits.size()) out.append(marks.decimal).append(digits.substr(whole + 1));
  return out;
}

}  // namespace adam
