#include "app/files.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <random>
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
  // De uma vez, e não letra por letra: uma imagem tem megabytes.
  std::error_code code;
  const std::uintmax_t size = fs::file_size(path, code);
  std::string text(code ? 0 : static_cast<std::size_t>(size), '\0');
  file.read(text.data(), static_cast<std::streamsize>(text.size()));
  text.resize(static_cast<std::size_t>(file.gcount()));
  if (code || file.bad()) return std::unexpected(Error{"não consegui ler", name});
  return text;
}

Result<void> writeFile(const fs::path& path, const std::string& name, std::span<const std::byte> bytes) {
  fs::path partial = path;
  // Duas Adams podem gravar o mesmo arquivo: o sorteio separa os pedaços.
  partial += std::format(".{:08x}.parte", std::random_device{}());
  std::ofstream file(partial, std::ios::binary);
  file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  file.close();
  std::error_code code;
  if (file) fs::rename(partial, path, code);
  if (file && !code) return {};
  fs::remove(partial, code);
  return std::unexpected(Error{"não consegui gravar", name});
}

Result<void> makeFolder(const std::string& folder) {
  std::error_code code;
  if (!folder.empty()) std::filesystem::create_directories(pathOf(folder), code);
  if (code) return std::unexpected(Error{"não consegui criar a pasta", folder});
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
