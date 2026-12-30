#pragma once
#include <cstddef>
#include <filesystem>
#include <span>
#include <string>

#include "base/error.hpp"

namespace adam {

// Os argumentos chegam em UTF-8. name é como o arquivo aparece em um erro.
[[nodiscard]] std::filesystem::path pathOf(const std::string& text);
[[nodiscard]] Result<std::string> readFile(const std::filesystem::path& path, const std::string& name);
// Grava ao lado e troca no fim: uma queda no meio não estraga o arquivo anterior.
[[nodiscard]] Result<void> writeFile(const std::filesystem::path& path, const std::string& name,
                                     std::span<const std::byte> bytes);
// Com as de cima, se faltarem. Vazia não cria nada.
[[nodiscard]] Result<void> makeFolder(const std::string& folder);
// Um arquivo que o jogo citou. Só vale dentro da pasta dele.
[[nodiscard]] Result<std::string> readAsset(const std::filesystem::path& game, const std::string& name);

}  // namespace adam
