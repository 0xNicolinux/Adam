#include "json.hpp"
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace adam {
void fail(const std::string &message) { throw std::runtime_error(message); }

fs::path pathOf(const std::string &utf8) {
  return fs::path(std::u8string(utf8.begin(), utf8.end()));
}
std::string textOf(const fs::path &path) {
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}
J parse(const std::string &text, const std::string &where) {
  try {
    return J::parse(text);
  } catch (const J::exception &e) {
    // "[json.exception.parse_error.101] parse error at line 1, column 2: ..."
    std::string why = e.what();
    if (const auto at = why.find("] "); at != std::string::npos)
      why.erase(0, at + 2);
    fail("JSON inválido em " + where + ": " + why);
  }
}
std::string readFile(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  check(in.good() && !fs::is_directory(path),
        "não foi possível abrir " + textOf(path));
  return {std::istreambuf_iterator<char>(in), {}};
}
J readJson(const fs::path &path) { return parse(readFile(path), textOf(path)); }
std::string dump(const J &value) {
  try {
    return value.dump();
  } catch (const J::exception &) {
    fail("o estado tem um texto que não é UTF-8 (string.sub cortou um acento?)");
  }
}
void writeFile(const fs::path &path, const std::string &text) {
  auto draft = path;
  draft += ".tmp";
  std::ofstream out(draft, std::ios::binary);
  out << text;
  out.close();
  check(out.good(), "não foi possível gravar " + textOf(path));
  fs::rename(draft, path);
}
const J *lookup(const J &state, const std::string &path) {
  const J *at = &state;
  for (size_t start = 0; start <= path.size();) {
    const auto dot = std::min(path.find('.', start), path.size());
    const auto key = path.substr(start, dot - start);
    start = dot + 1;
    const J *next = nullptr;
    if (at->is_object()) {
      if (const auto it = at->find(key); it != at->end())
        next = &*it;
    } else if (at->is_array()) {
      for (const auto &item : *at)
        if (item.is_object() && item.value("id", J()) == key)
          next = &item;
      if (!next && !key.empty() && key.size() < 9 &&
          key.find_first_not_of("0123456789") == std::string::npos) {
        const auto index = std::stoul(key);
        if (index >= 1 && index <= at->size())
          next = &(*at)[index - 1];
      }
    }
    if (!next)
      return nullptr;
    at = next;
  }
  return at;
}
} // namespace adam
