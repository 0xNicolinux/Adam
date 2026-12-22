#pragma once
#include <filesystem>
#include <string>

namespace adam {
// Recursos de um projeto são nomes de arquivo, sem pastas.
inline bool plainName(const std::string &file, const char *extension = "") {
  return std::filesystem::path(file).filename() == file &&
         file.ends_with(extension);
}
} // namespace adam
