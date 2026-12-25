#include "app/files.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <span>
#include <string>
#include <system_error>

#include "base/error.hpp"

namespace adam {

namespace fs = std::filesystem;

fs::path pathOf(const std::string& text) { return {std::u8string(text.begin(), text.end())}; }

Result<std::string> readFile(const fs::path& path, const std::string& name) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return std::unexpected(Error{"não consegui abrir", name});
  std::string text{std::istreambuf_iterator<char>(file), {}};
  if (file.bad()) return std::unexpected(Error{"não consegui ler", name});
  return text;
}

Result<void> writeFile(const fs::path& path, const std::string& name, std::span<const std::byte> bytes) {
  fs::path partial = path;
  partial += ".parte";
  std::ofstream file(partial, std::ios::binary);
  file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  file.close();
  std::error_code code;
  if (file) fs::rename(partial, path, code);
  if (!file || code) return std::unexpected(Error{"não consegui gravar", name});
  return {};
}

Result<std::string> readAsset(const fs::path& game, const std::string& name) {
  const fs::path path = pathOf(name);
  if (path.has_root_path() || std::ranges::contains(path, fs::path(".."))) {
    return std::unexpected(Error{"o arquivo precisa estar na pasta do jogo", name});
  }
  return readFile(game / path, name);
}

}  // namespace adam
